#include "platform.h"
namespace hal { void pinWrite(int g,int l){digitalWrite(g,l);} int adcRead(int g){return analogRead(g);} }
