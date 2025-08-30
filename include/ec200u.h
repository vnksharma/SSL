#pragma once

#include <Arduino.h>
#include "log.h"
#include "ntw.h"

#define RXD1 18
#define TXD1 19
#define MC60_BAUD 115200

#define _ec200uSerial Serial1
#define _ec200uSerialChannel SERIAL_8N1
#define OK_TIMEOUT 50
#define RETRIES 1

class EC200U
{
private:
    EC200U();
    static EC200U *_ec200u;
    static EC200U *instance();
    static int ntp;
    static int warningCount;
    static void timePayload(String payload);

public:
    static void setup();
    static void send(const char *str);
    static bool send_ok(const char *str, size_t timeout = OK_TIMEOUT, const char *ok_str = "OK", int retries = RETRIES);
    static String query(const char *str, bool ignore_one_line = true, size_t timeout = OK_TIMEOUT);
    static void loop();
    static void initialize();
    static void loopedDelay(unsigned long delay);
    // Move the process method from private to public
    static void process(String payload);
};