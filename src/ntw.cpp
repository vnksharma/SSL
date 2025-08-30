
#include "ntw.h"
#include "ec200u.h"
#include "main.h"

// Private constructor
NTW::NTW()
{
}

// Static member initialization
NTW *NTW::_gsm = 0;
bool NTW::ntw_ready = false;
long NTW::_lastPublish = 0;
long NTW::_lastPing = 0;
static int reconnectAttempts = 0; // Limit reconnections, made static

NTW *NTW::instance()
{
    if (_gsm == 0)
        _gsm = new NTW();
    return _gsm;
}

// Helper function to wait for a specific payload response
bool NTW::wait_for_payload(const char* str, const char* expected_prefix, size_t timeout) {
    EC200U::send(str);
    char response[256] = {0}; // Buffer for response
    auto start = millis();
    bool is_dns_query = (strcmp(expected_prefix, "+QIDNSGIP:") == 0); // Check if waiting for DNS response
    while (millis() - start < timeout) {
        if (_ec200uSerial.available()) {
            String data = _ec200uSerial.readStringUntil('\n');
            data.trim();
            EC200U::process(data);
            if (data.startsWith(expected_prefix) || (is_dns_query && data.startsWith("+QIURC: \"dnsgip\""))) {
                Serial.print(F("< RX EC200U (Expected) : "));
                Serial.println(data);
                return true;
            } else if (data.length() > 0) {
                strncat(response, data.c_str(), sizeof(response) - strlen(response) - 1);
                strncat(response, "\n", sizeof(response) - strlen(response) - 1);
                Serial.print(F("< RX EC200U (Unexpected) : "));
                Serial.println(data);
            }
        }
    }
    Serial.print(F("Timeout waiting for payload: "));
    Serial.println(expected_prefix);
    Serial.print(F("Received:\n"));
    Serial.println(response);
    return false;
}

void NTW::setup()
{
    Serial.println(F("--- EC200U Network Setup"));
    ntw_ready = false;

    // Verify modem time for certificate validation
    Serial.println(F("--- Checking modem time for certificate validation..."));
    if (!EC200U::send_ok("AT+QLTS=1", 5000)) {
        Serial.println(F("--- Failed to retrieve modem time. Certificate validation may fail."));
    }
    EC200U::loopedDelay(1000);

    // Verify certificate presence
    Serial.println(F("--- Checking certificate presence..."));
    if (!EC200U::send_ok("AT+QFLST=\"UFS:isrgrootx1.pem\"", 5000)) {
        Serial.println(F("--- CA certificate (isrgrootx1.pem) not found. Upload to UFS."));
        return;
    }

    // Deactivate any old PDP context
    EC200U::loopedDelay(2000);
    if (!EC200U::send_ok("AT+QIDEACT=1", 5000, "OK")) {
        Serial.println(F("--- Failed to deactivate PDP context, continuing anyway."));
    }
    EC200U::loopedDelay(1000);

    // Set APN
    char apnCmd[50];
    snprintf(apnCmd, sizeof(apnCmd), "AT+QICSGP=1,1,\"%s\",\"\",\"\",1", APN);
    if (!EC200U::send_ok(apnCmd, 5000)) {
        Serial.println(F("--- Failed to set APN. Check your APN settings."));
        return;
    }
    EC200U::loopedDelay(1000);

    // Activate PDP context with retry
    for (int i = 0; i < 3; i++) {
        if (EC200U::send_ok("AT+QIACT=1", 10000, "OK", 1)) {
            break;
        }
        Serial.println(F("--- Failed to activate PDP context. Retrying..."));
        EC200U::loopedDelay(2000);
        if (i == 2) {
            Serial.println(F("--- PDP context activation failed after retries."));
            return;
        }
    }
    EC200U::loopedDelay(1000);

    // Check signal strength
    Serial.println(F("--- Checking signal strength..."));
    EC200U::send_ok("AT+CSQ", 5000);
    EC200U::loopedDelay(500);

    // Check modem firmware version
    Serial.println(F("--- Checking modem firmware..."));
    EC200U::send_ok("AT+GMR", 5000);
    EC200U::loopedDelay(500);

    // Resolve DNS for MQTT server
    Serial.println(F("--- Resolving MQTT server DNS..."));
    char dnsCmd[100];
    snprintf(dnsCmd, sizeof(dnsCmd), "AT+QIDNSGIP=1,\"%s\"", MQTT_SERVER);
    if (wait_for_payload(dnsCmd, "+QIDNSGIP:", 15000)) {
        Serial.println(F("--- DNS resolution successful."));
    } else {
        Serial.println(F("--- Failed to resolve MQTT server DNS."));
        return;
    }
    EC200U::loopedDelay(1000);

    // Configure MQTT SSL parameters
    Serial.println(F("--- Configuring MQTT SSL..."));
    if (!EC200U::send_ok("AT+QMTCFG=\"ssl\",0,1,2", 5000)) {
        Serial.println(F("--- Failed to enable SSL for MQTT."));
        return;
    }
    EC200U::send_ok("AT+QSSLCFG=\"sslversion\",2,4", 5000); // All SSL versions
    // Try specific ciphers with fallback
    if (!EC200U::send_ok("AT+QSSLCFG=\"ciphersuite\",2,0xC02F", 5000)) {
        Serial.println(F("--- Failed to set cipher 0xC02F, trying 0xC030..."));
        if (!EC200U::send_ok("AT+QSSLCFG=\"ciphersuite\",2,0xC030", 5000)) {
            Serial.println(F("--- Failed to set cipher 0xC030, trying all ciphers..."));
            EC200U::send_ok("AT+QSSLCFG=\"ciphersuite\",2,0xFFFF", 5000); // All ciphers
        }
    }
    EC200U::send_ok("AT+QSSLCFG=\"seclevel\",2,1", 5000); // Require CA certificate
    EC200U::send_ok("AT+QSSLCFG=\"cacert\",2,\"UFS:isrgrootx1.pem\"", 5000); // Use existing certificate
    EC200U::send_ok("AT+QSSLCFG=\"ignorelocaltime\",2,0", 5000); // Enforce time validation
    // Enable SNI
    char sniCmd[100];
    snprintf(sniCmd, sizeof(sniCmd), "AT+QSSLCFG=\"sni\",2,\"%s\"", MQTT_SERVER);
    if (!EC200U::send_ok(sniCmd, 5000)) {
        Serial.println(F("--- Failed to set SNI."));
    }
    EC200U::loopedDelay(1000);

    // Enable SSL logging
    Serial.println(F("--- Enabling SSL logging..."));
    EC200U::send_ok("AT+QSSLLOG=1", 5000);

    // Open MQTT connection
    Serial.println(F("--- Attempting to open MQTT connection..."));
    snprintf(dnsCmd, sizeof(dnsCmd), "AT+QMTOPEN=0,\"%s\",%d", MQTT_SERVER, MQTT_PORT);
    if (wait_for_payload(dnsCmd, "+QMTOPEN: 0,0", 90000)) {
        Serial.println(F("--- MQTT connection opened successfully. Attempting to connect..."));
        snprintf(dnsCmd, sizeof(dnsCmd), "AT+QMTCONN=0,\"esp32_device\",\"%s\",\"%s\"", MQTT_USERNAME, MQTT_PASSWORD);
        if (wait_for_payload(dnsCmd, "+QMTCONN: 0,0,0", 60000)) {
            Serial.println(F("--- MQTT Connected!"));
            ntw_ready = true;
            reconnectAttempts = 0;
        } else {
            Serial.println(F("--- Failed to connect to MQTT broker."));
            ntwReconnect();
        }
    } else {
        Serial.println(F("--- Failed to open MQTT connection."));
        // Log SSL state
        EC200U::send_ok("AT+QSSLCFG=\"sslstate\",2", 5000);
        ntwReconnect();
    }
}

void NTW::loop()
{
    EC200U::loop();
    if (!ntw_ready && (millis() - _lastPing >= (10000 * (reconnectAttempts + 1))) && reconnectAttempts < 5) {
        Serial.println(F("--- Network not ready, attempting reconnect..."));
        ntwReconnect();
        _lastPing = millis();
    } else if (reconnectAttempts >= 5) {
        Serial.println(F("--- Max reconnect attempts reached. Pausing retries."));
        EC200U::loopedDelay(60000); // Wait 60 seconds
        reconnectAttempts = 0;
    } else if (ntw_ready && millis() - _lastPublish >= PUBLISH_INTERVAL) {
        NTW::publish("test-topic", "hello");
        _lastPublish = millis();
    }
}

void NTW::openConnectPayload(String payload)
{
    if (payload.startsWith("+QMTOPEN: 0,")) {
        if (!payload.startsWith("+QMTOPEN: 0,0")) {
            Serial.print(F("--- MQTT open failed with error: "));
            Serial.println(payload);
            ntwReconnect();
        }
    }
}

void NTW::qmtConnPayload(String payload)
{
    if (payload.startsWith("+QMTCONN: 0,1,") || payload.startsWith("+QMTCONN: 0,2,") || payload.startsWith("+QMTSTAT: 0,1")) {
        Serial.println(F("--- MQTT Connection Failed or Disconnected. Reconnecting..."));
        ntwReconnect();
    }
}

void NTW::publish(String event, String data)
{
    if (!isConnectedToInternet()) {
        Serial.println(F("--- Cannot publish, network not ready."));
        return;
    }
    char cmd[100];
    snprintf(cmd, sizeof(cmd), "AT+QMTPUBEX=0,1,1,0,\"test/%s\",%d", event.c_str(), data.length());
    if (EC200U::send_ok(cmd, 5000)) {
        EC200U::loopedDelay(500);
        EC200U::send(data.c_str());
        if (wait_for_payload("", "+QMTPUBEX: 0,0", 5000)) {
            Serial.println(F("--- MQTT Data Publish OK"));
        } else {
            Serial.println(F("--- MQTT Data Publish Failed"));
        }
    } else {
        Serial.println(F("--- Failed to send publish command"));
    }
}

void NTW::ntwReconnect()
{
    Serial.println(F("--- MQTT Connection Failed, Reconnecting..."));
    ntw_ready = false;
    reconnectAttempts++;
    EC200U::send_ok("AT+QMTCLOSE=0", 5000);
    EC200U::send_ok("AT+QIDEACT=1", 5000);
    EC200U::loopedDelay(2000);
    if (!EC200U::send_ok("AT", 5000)) {
        Serial.println(F("--- Modem not responding. Attempting reset..."));
        EC200U::send_ok("AT+CFUN=0", 5000);
        EC200U::loopedDelay(5000);
        EC200U::send_ok("AT+CFUN=1", 5000);
        EC200U::loopedDelay(5000);
    }
    EC200U::loopedDelay(1000 * reconnectAttempts); // Exponential backoff
    setup();
}

bool NTW::isConnectedToInternet()
{
    return ntw_ready;
}
