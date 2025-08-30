#include "ec200u.h"
#include "ntw.h"
#include "main.h"
#include <Arduino.h>
#include <TimeLib.h>

EC200U *EC200U::_ec200u = 0;
int EC200U::ntp = 0;
int EC200U::warningCount = 0;

EC200U::EC200U()
{
}

EC200U *EC200U::instance()
{
    if (_ec200u == 0)
        _ec200u = new EC200U();
    return _ec200u;
}

void EC200U::initialize()
{
    _ec200uSerial.begin(MC60_BAUD, _ec200uSerialChannel, RXD1, TXD1);
}

void EC200U::timePayload(String payload)
{
    if (timeStatus() == timeSet)
        return;
    int yr = (int)payload.substring(9, 11).toInt();
    int mnth = (int)payload.substring(12, 14).toInt();
    int day = (int)payload.substring(15, 17).toInt();
    int hr = (int)payload.substring(18, 20).toInt();
    int min = (int)payload.substring(21, 23).toInt();
    int sec = (int)payload.substring(24, 26).toInt();
    setTime(hr, min, sec, day, mnth, yr);
    adjustTime((5 * 60 + 30) * 60);
    msgln("NTP Time Sync Done");
    EC200U::ntp = 1;
}

void EC200U::setup()
{
    msgln("EC200U Modem Setup");

    EC200U::send_ok("AT", 500);
    EC200U::loop();
    EC200U::send_ok("AT+CCID", 500);
    EC200U::loop();
    EC200U::send_ok("AT+CREG?;+CGREG?", 500);
    EC200U::loop();
    EC200U::send_ok("AT+QLTS=1", 500);
    EC200U::loop();
    
    auto start_millis = millis();
    while (timeStatus() != timeSet) {
        if (EC200U::ntp == 0) {
            msgln("NTP Time Sync Error");
            EC200U::ntp = 1;
        }
        if (millis() - start_millis >= 30000) {
            msgln("NTP Time Sync Timeout. Continuing without time sync.");
            return;
        }
    }
}

void EC200U::send(const char *str)
{
    _ec200uSerial.println(str);
    delay(1);
}

bool EC200U::send_ok(const char *str, size_t timeout, const char *ok_str, int retries)
{
    for (int i = 0; i < retries; i++) {
        EC200U::send(str);
        auto start = millis();
        while ( millis() - start < timeout ) {
            if (_ec200uSerial.available()) {
                String data = _ec200uSerial.readStringUntil('\n');
                if (data.startsWith(ok_str)) {
                    debugln(String("< RX EC200U (OK) : ") + data);
                    return true;
                }
                EC200U::process(data);
            }
        }
    }
    debugln(String(str) + " didn't give expected OK response");
    return false;
}

String EC200U::query(const char *str, bool ignore_one_line, size_t timeout)
{
    EC200U::send(str);
    auto start = millis();
    bool take = !ignore_one_line;
    while (millis() - start < timeout) {
        if (_ec200uSerial.available()) {
            String data =_ec200uSerial.readStringUntil('\n');
            return data;
        }
    }
    return "";
}

void EC200U::loop()
{
    while (_ec200uSerial.available())
      EC200U::process(_ec200uSerial.readStringUntil('\n'));
}

void EC200U::loopedDelay(unsigned long delay)
{
    auto start = millis();
    while (millis() - start < delay)
        EC200U::loop();
}

void EC200U::process(String payload)
{
    debugln(String("< RX EC200U : ") + payload);
    if (payload.startsWith("+QLTS: "))
        EC200U::timePayload(payload);
    else if (payload.startsWith("+QMTOPEN: "))
        NTW::openConnectPayload(payload);
    else if (payload.startsWith("+QMTCONN: "))
        NTW::qmtConnPayload(payload);
    else if (payload.startsWith("+QMTCLOSE: "))
        EC200U::send_ok((String("AT+QMTOPEN=0,\"") + MQTT_SERVER + "\"," + MQTT_PORT).c_str(), 10000);
}