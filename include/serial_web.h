#pragma once
#include <Arduino.h>

void initSerialWeb();
void handleSerialWeb();
void webLog(const char* msg);
inline void webLog(const String& msg) { webLog(msg.c_str()); }
void webLogf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
