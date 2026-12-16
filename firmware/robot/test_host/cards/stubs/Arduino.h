#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <algorithm>
using std::min; using std::max;
typedef bool boolean; typedef uint8_t byte;
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define PI 3.14159265f
template<class T, class L, class H> auto constrain(T a, L l, H h) -> decltype(a+l+h) { return a<l?l:(a>h?h:a); }
long map(long x, long a, long b, long c, long d);
unsigned long millis(); unsigned long micros(); void delay(unsigned long); void delayMicroseconds(unsigned int);
void pinMode(uint8_t, uint8_t); void digitalWrite(uint8_t, uint8_t); int digitalRead(uint8_t);
void analogWrite(uint8_t, int); int analogRead(uint8_t);
extern "C" int64_t esp_timer_get_time();
void analogReadResolution(uint8_t); unsigned long pulseIn(uint8_t, uint8_t, unsigned long = 1000000UL); template<class T> const T& constrain_(const T& a){return a;}
void tone(uint8_t, unsigned int, unsigned long = 0); void noTone(uint8_t);
class String { std::string v; public: String(){} String(const char*s):v(s?s:""){} String(const std::string&s):v(s){} String(int x):v(std::to_string(x)){} String(char c):v(1,c){}
  const char* c_str() const {return v.c_str();} bool concat(const char*s){v.append(s);return true;} bool concat(char c){v.push_back(c);return true;} bool concat(const char*s, unsigned n){v.append(s,n);return true;}
  bool concat(const String&o){v+=o.v;return true;} unsigned length() const {return v.size();} char charAt(unsigned i) const {return v.at(i);} char operator[](unsigned i) const {return v.at(i);} bool reserve(unsigned n){v.reserve(n);return true;}
  String operator+(const String&o) const {return String(v+o.v);} String& operator+=(const String&o){v+=o.v;return *this;} String& operator+=(const char*o){v+=o;return *this;} friend String operator+(const char*a,const String&b){return String(std::string(a)+b.v);}
  bool operator==(const String&o) const {return v==o.v;} bool isEmpty() const {return v.empty();} int indexOf(char c) const {auto p=v.find(c);return p==std::string::npos?-1:(int)p;} String substring(unsigned a, unsigned b) const {return String(v.substr(a,b-a));} void trim(){} void toUpperCase(){} void replace(const char*, const char*){} void replace(const String&, const String&){} int toInt() const {return atoi(v.c_str());} };
class Print { public: size_t write(uint8_t){return 1;} size_t write(const uint8_t*, size_t n){return n;}
 template<class...A> int printf(const char*, A...){return 0;} template<class T> size_t print(T){return 0;} template<class T> size_t println(T){return 0;} size_t println(){return 0;} };
class HardwareSerial : public Print { public: void begin(unsigned long){} int available(){return 0;} int read(){return -1;} operator bool(){return true;} };
extern HardwareSerial Serial;
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)
