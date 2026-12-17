#pragma once
#include <Arduino.h>

void initSerialWeb();
void handleSerialWeb();
void webLog(const String& msg);