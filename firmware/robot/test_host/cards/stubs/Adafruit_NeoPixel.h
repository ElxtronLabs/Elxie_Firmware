#pragma once
#include <Arduino.h>
#define NEO_GRB 0
#define NEO_KHZ800 0
class Adafruit_NeoPixel { public: Adafruit_NeoPixel(uint16_t=0, int16_t=0, int=0){} void begin(){} void show(){} void clear(){} void setBrightness(uint8_t){} uint8_t getBrightness() const {return 0;}
 void setPixelColor(uint16_t, uint32_t){} void setPixelColor(uint16_t, uint8_t, uint8_t, uint8_t){} uint32_t getPixelColor(uint16_t) const {return 0;} uint16_t numPixels() const {return 30;} void fill(uint32_t=0, uint16_t=0, uint16_t=0){}
 static uint32_t Color(uint8_t r, uint8_t g, uint8_t b){return (r<<16)|(g<<8)|b;} static uint32_t ColorHSV(uint16_t, uint8_t=255, uint8_t=255){return 0;} static uint32_t gamma32(uint32_t x){return x;} };
