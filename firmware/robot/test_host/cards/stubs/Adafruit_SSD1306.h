#pragma once
#include <Adafruit_GFX.h>
#include <Wire.h>
#define SSD1306_SWITCHCAPVCC 2
#define SSD1306_WHITE 1
#define SSD1306_BLACK 0
#define WHITE 1
#define BLACK 0
class Adafruit_SSD1306 : public Adafruit_GFX { public: Adafruit_SSD1306(uint8_t w=128, uint8_t h=64, TwoWire* t=nullptr, int8_t r=-1, uint32_t a=0, uint32_t b=0){} bool begin(uint8_t=0, uint8_t=0, bool=true, bool=true){return true;}
 void display(){} void clearDisplay(){} uint8_t* getBuffer(){return nullptr;} void dim(bool){} void ssd1306_command(uint8_t){} };
