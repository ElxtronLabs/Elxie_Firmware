#pragma once
#include <Arduino.h>
#define WIFI_STA 1
class WiFiClass { public: void mode(int){} void disconnect(){} void macAddress(uint8_t*){} String macAddress(){return String();} };
extern WiFiClass WiFi;
