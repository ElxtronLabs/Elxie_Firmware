#pragma once
#include <Arduino.h>
class Adafruit_GFX : public Print { public: Adafruit_GFX(int16_t w=128,int16_t h=64){} void setTextSize(uint8_t){} void setTextColor(uint16_t){} void setTextColor(uint16_t,uint16_t){} void setCursor(int16_t,int16_t){}
 void drawPixel(int16_t,int16_t,uint16_t){} void fillRect(int16_t,int16_t,int16_t,int16_t,uint16_t){} void drawRect(int16_t,int16_t,int16_t,int16_t,uint16_t){} void drawLine(int16_t,int16_t,int16_t,int16_t,uint16_t){}
 void fillCircle(int16_t,int16_t,int16_t,uint16_t){} void drawCircle(int16_t,int16_t,int16_t,uint16_t){} void fillRoundRect(int16_t,int16_t,int16_t,int16_t,int16_t,uint16_t){} void drawRoundRect(int16_t,int16_t,int16_t,int16_t,int16_t,uint16_t){}
 void fillTriangle(int16_t,int16_t,int16_t,int16_t,int16_t,int16_t,uint16_t){} void drawTriangle(int16_t,int16_t,int16_t,int16_t,int16_t,int16_t,uint16_t){} void drawBitmap(int16_t,int16_t,const uint8_t*,int16_t,int16_t,uint16_t){}
 void getTextBounds(const char*,int16_t,int16_t,int16_t*,int16_t*,uint16_t*,uint16_t*){} void setTextWrap(bool){} int16_t width() const {return 128;} int16_t height() const {return 64;} void fillScreen(uint16_t){} void drawFastHLine(int16_t,int16_t,int16_t,uint16_t){} void drawFastVLine(int16_t,int16_t,int16_t,uint16_t){} void setRotation(uint8_t){} void invertDisplay(bool){} };
