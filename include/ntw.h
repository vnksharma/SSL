#pragma once

#include <Arduino.h>
#include "log.h"
#include "ec200u.h"

#define APN "www"

// New MQTT Credentials
#define MQTT_SERVER "mqtts-lets.balwaan.com"
#define MQTT_PORT 8883
#define MQTT_USERNAME "mqtts-lets-balwaan"
#define MQTT_PASSWORD "Balwaan1234"

#define PUBLISH_INTERVAL 30000

class NTW
{
private:
    static long _lastPublish;
    static long _lastPing;

    static void ntwReconnect();
    static void mqttCallback(String topic, String payload);
    static void sendPing();
    
    NTW();
    static NTW *_gsm;
    static NTW *instance();
    static bool wait_for_payload(const char* str, const char* expected_prefix, size_t timeout);

public:
    static bool ntw_ready;
    static void setup();
    static void loop();
    static void publish(String event, String data);
    static void openConnectPayload(String payload);
    static void qmtConnPayload(String payload);
    static bool isConnectedToInternet();
};