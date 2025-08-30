#pragma once

#define DEBUG 1
#define LOG 1
#define MSG 1

#define SERIAL_BAUD 115200

#if DEBUG == 1
#define debug(x) Serial.println(x)
#define debugln(x) Serial.println(x)
#else
#define debug(x)
#define debugln(x)
#endif

#if LOG == 1
#define log(x) Serial.print(x)
#define logln(x) Serial.println(x)
#else
#define log(x)
#define logln(x)
#endif

#if MSG == 1
#define msg(x) Serial.println("--- " + String(x))
#define msgln(x) Serial.println("--- " + String(x))
#else
#define msg(x)
#define msgln(x)
#endif