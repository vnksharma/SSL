#include "main.h"

void setup()
{
    Serial.begin(SERIAL_BAUD);
    Serial.println("System Started");

    EC200U::initialize();
    EC200U::setup();
    NTW::setup();
}

void loop()
{
    delay(5000);
    EC200U::loop();
    NTW::loop();

    while (Serial.available()) {
        String payload = Serial.readStringUntil('\n');
        _ec200uSerial.println(payload);
    }
}