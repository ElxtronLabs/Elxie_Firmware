#include <Arduino.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <string>
#define private public  // test access to the remote's button state
#include "remote_link.h"
#undef private
#include "card_coding.h"
#include "card_reader.h"
#include "app.h"
#include "face.h"
#include "sound.h"
#include "lights.h"
#include "motion.h"
#include "sensor_hub.h"
#include "blocks_config.h"
static unsigned long t=0; unsigned long millis(){return t;}
HardwareSerial Serial;
static std::string lastBig;
Face face; void Face::message(const char* b,const char*){lastBig=b;}
Sound sound; uint32_t Sound::playEffect(uint8_t){return 0;}
Lights lights; void Lights::off(){}
Motion motion; void Motion::stop(){}
SensorHub sensors;
RemoteLink remote;
static bool running=false; static int runs=0; static size_t lastLen=0;
namespace app { bool running(){return ::running;} void stopProgram(){::running=false;} bool stoppedBySafety(){return false;}
 bool safetyRecoveryPending(){return false;}
 bool runImage(const uint8_t*, size_t n, bool, elx::LoadError*){ ::running=true; runs++; lastLen=n; return true;} }
namespace cards { const char* name(uint8_t){return "";} }
void touch(bool on){ const_cast<SensorState&>(sensors.state()).touch[0]=on; }
void btn(int bit, bool on){ remote.connected_=true; if(on) remote.buttons_|=1u<<bit; else remote.buttons_&=~(1u<<bit); }
void step(int ms){ for(int i=0;i<ms;i+=10){t+=10; cardcode::tick(10);} }
void tap(){ touch(true); step(30); touch(false); step(30); }
void pressA(){ btn(REMOTE_BTN_A,true); step(30); btn(REMOTE_BTN_A,false); step(30); }
int main(){
  touch(false);
  // opened from the menu with the stick still pressed: that press must not run anything
  btn(REMOTE_BTN_STICK,true); cardcode::start(); assert(cardcode::active() && lastBig=="Card Coding");
  step(100); btn(REMOTE_BTN_STICK,false); step(50); assert(runs==0);
  tap(); assert(runs==0 && lastBig=="No steps yet");
  cardcode::onCard(cards::CARD_START); step(2000); assert(lastBig=="Card Coding");   // START: nothing
  cardcode::onCard(cards::CARD_FORWARD); assert(lastBig=="1 Forward");
  cardcode::onCard(cards::CARD_HAPPY); assert(lastBig=="2 Happy");
  cardcode::onCard(cards::INVALID); assert(lastBig=="Try again"); step(2000); assert(lastBig=="2 Happy");
  tap(); assert(runs==1 && running);
  cardcode::onCard(cards::CARD_SPIN);                        // ignored while running
  tap(); assert(!running && lastBig=="Stopped"); step(2500); assert(lastBig=="2 Happy");
  pressA(); assert(runs==2 && running); pressA(); assert(!running); step(2500);   // remote A runs / stops
  tap(); running=false; step(50); assert(lastBig=="Done!"); step(2500); assert(lastBig=="2 Happy");
  // A + B together is the e-stop, not "run"
  btn(REMOTE_BTN_B,true); btn(REMOTE_BTN_A,true); step(50); btn(REMOTE_BTN_A,false); btn(REMOTE_BTN_B,false); step(50);
  assert(runs==3 || runs==2); int before=runs;
  // B: back to the menu, steps kept
  btn(REMOTE_BTN_B,true); step(30); btn(REMOTE_BTN_B,false); assert(cardcode::takeLeave()); cardcode::end(); assert(!cardcode::active());
  cardcode::onCard(cards::CARD_BACK);                        // outside Card Coding: nothing
  cardcode::start(); assert(lastBig=="2 Happy"); assert(runs==before);
  for(int i=0;i<25;i++) cardcode::onCard(cards::CARD_BACK); assert(lastBig=="Full!");
  tap(); assert(runs==before+1); printf("20-step image %zu bytes\n", lastLen); running=false; step(3000);
  cardcode::onCard(cards::CARD_STOP); assert(lastBig=="Cleared"); step(2000); assert(lastBig=="Card Coding");
  assert(cardcode::active());                                // STOP clears but stays in Card Coding
  puts("flow OK");
}
