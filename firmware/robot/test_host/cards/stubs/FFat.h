#pragma once
#include <Arduino.h>
class File { public: operator bool() const {return false;} size_t read(uint8_t*, size_t){return 0;} size_t write(const uint8_t*, size_t){return 0;} size_t size(){return 0;} void close(){} };
class FFatFS { public: bool begin(bool=false){return true;} File open(const char*, const char* ="r"){return File();} bool exists(const char*){return false;} bool remove(const char*){return true;} bool rename(const char*,const char*){return true;} bool format(){return true;} };
extern FFatFS FFat;
