#pragma once
#include <Arduino.h>
struct esp_ble_gatts_cb_param_t {};
class BLEServer; class BLECharacteristic;
class BLEServerCallbacks { public: virtual ~BLEServerCallbacks(){} virtual void onConnect(BLEServer*){} virtual void onDisconnect(BLEServer*){} virtual void onMtuChanged(BLEServer*, esp_ble_gatts_cb_param_t*){} };
class BLECharacteristicCallbacks { public: virtual ~BLECharacteristicCallbacks(){} virtual void onWrite(BLECharacteristic*){} };
class BLEServer {}; class BLECharacteristic {}; class BLEService {}; class BLEAdvertising {};
class BLEAddress { public: String toString(){return String();} };
class BLEDevice { public: static BLEAddress getAddress(){return BLEAddress();} };
