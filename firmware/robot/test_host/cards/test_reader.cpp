#include <Arduino.h>
#include "card_reader.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
// --- fake hardware: 16 mux channels
static uint16_t adc[16]; static int sel=0; static unsigned long t=0;
unsigned long millis(){return t;} unsigned long micros(){return t*1000;}
void digitalWrite(uint8_t p, uint8_t v){int b= p==4?0: p==5?1: p==6?2: p==17?3:-1; if(b>=0){ if(v) sel|=1<<b; else sel&=~(1<<b);} }
int analogRead(uint8_t){return adc[sel];}
extern "C" void esp_rom_delay_us(uint32_t){}
HardwareSerial Serial;
namespace storage{ bool loadBlob(const char*,void*,size_t){return false;} bool saveBlob(const char*,const void*,size_t){return true;} }
static const uint8_t ch[6]={14,8,10,12,13,11};
void showCard(int code){ for(int i=0;i<16;i++) adc[i]=3500; if(code<0) return; uint8_t c=cards::codeToCells(code); for(int i=0;i<6;i++) adc[ch[i]]= (c>>i)&1 ? 300:3300; }
int run(int ms){int ev=cards::NONE; for(int i=0;i<ms;i++){t++; cards::poll(t); int e=cards::takeEvent(); if(e!=cards::NONE){assert(ev==cards::NONE); ev=e;}} return ev;}
int main(){
  cards::begin();
  assert(!cards::initialScanReady());
  showCard(12); assert(run(100)==cards::NONE); assert(!cards::initialScanReady());
  assert(run(200)==12); assert(cards::initialScanReady());
  showCard(-1); assert(run(500)==cards::NONE);
  showCard(11); assert(run(100)==cards::NONE); assert(run(200)==11);   // debounce ~150 ms
  assert(run(2000)==cards::NONE);                                      // held in: counted once
  showCard(3); assert(run(500)==cards::NONE);                           // swapped without empty slot: ignored
  showCard(-1); assert(run(300)==cards::NONE); assert(cards::slotEmpty());
  showCard(3); assert(run(300)==3);
  showCard(-1); run(300);
  // flicker shorter than debounce is ignored
  for(int k=0;k<5;k++){ showCard(5); run(60); showCard(-1); run(60);} assert(run(300)==cards::NONE);
  // one bad cell -> INVALID
  showCard(9); adc[ch[2]] = adc[ch[2]]<1800?3300:300; assert(run(300)==cards::NONE); assert(run(600)==cards::INVALID);
  assert(run(2000)==cards::NONE);                     // reported once
  showCard(9); assert(run(300)==9);                    // pushed in properly: still counts
  showCard(-1); run(300);
  // partial read for 200 ms then full: the full card counts
  showCard(6); adc[ch[0]] = adc[ch[0]]<1800?3300:300; run(200); showCard(6); assert(run(300)==6);
  showCard(-1); run(300);
  // Happy physical check: right-to-left sensors 11,13,12,10,8,14 = P b4 b3 b2 b1 b0
  showCard(11); printf("Happy on ch11(CornerBL)=%s\n", adc[11]>1800?"BLACK":"WHITE");
  for(int c=1;c<=11;c++){ showCard(-1); run(300); showCard(c); assert(run(300)==c);} 
  // --- Real readings from the robot (10 Dec 2026 log), in log order P b4 b3 b2 b1 b0
  auto set=[&](int P,int b4,int b3,int b2,int b1,int b0){ for(int i=0;i<16;i++) adc[i]=3000; adc[11]=P; adc[13]=b4; adc[12]=b3; adc[10]=b2; adc[8]=b1; adc[14]=b0; };
  auto emptySlot=[&]{ set(2840,2537,2363,2205,1786,2535); };
  auto emptySlot2=[&]{ set(2709,2380,2220,2035,1656,2364); };
  emptySlot(); run(300); assert(cards::slotEmpty()); emptySlot2(); run(300); assert(cards::slotEmpty());
  set(169,2065,2667,1189,154,191); assert(run(300)==3);            // Forward, pushed fully in
  emptySlot(); run(300);
  set(167,1981,2645,1371,168,1723); assert(run(1000)==cards::INVALID); // Forward half in (b0 not seen): bad read, try again
  emptySlot(); run(300);
  // --- calibration with the new commands
  auto cmd=[&](const char* c){ assert(cards::serialCommand(c)); };
  emptySlot(); cmd("calcard empty"); run(1200);
  set(168,169,170,168,154,191); cmd("calcard white"); run(1200);
  set(2054,2741,3225,3060,3557,3684); cmd("calcard black"); run(1200);
  cmd("calcard save"); cmd("cards?");
  emptySlot(); run(300); assert(cards::slotEmpty());
  set(169,2065,2667,1189,154,191); assert(run(300)==3);
  emptySlot(); run(300);
  set(168,169,170,168,154,191); assert(run(1000)==cards::INVALID);   // all-white card: never a valid code
  emptySlot(); run(300);
  // timed serial-monitor version runs through its three steps
  cmd("calcards"); emptySlot(); run(5200); set(168,169,170,168,154,191); run(5200); set(2054,2741,3225,3060,3557,3684); run(5200);
  emptySlot(); run(300); assert(cards::slotEmpty());

  // --- Robot ..16:FB:C8 (22 Dec 2026): slot built mirror-image. Real readings, P b4 b3 b2 b1 b0.
  auto emptyC8=[&]{ set(2744,2706,2929,3081,2697,3266); };
  emptyC8(); cmd("calcard empty"); run(1200);
  set(149,156,162,170,152,169); cmd("calcard white"); run(1200);
  set(1259,1508,2063,2150,1355,2365); cmd("calcard black"); run(1200);
  cmd("calcard save");
  auto fwdC8=[&]{ set(159,169,1439,2107,1075,171); };   // Forward as this robot sees it
  emptyC8(); run(300); fwdC8(); assert(run(300)==17);    // before orient: read backwards (code 17)
  run(500); cmd("calcard orient"); run(500);            // Forward held in: orient -> mirrored, no play event
  assert(run(500)==cards::NONE);
  emptyC8(); run(300); assert(cards::slotEmpty());
  fwdC8(); assert(run(300)==3);                          // Forward
  emptyC8(); run(300);
  set(155,574,170,2019,1151,171); assert(run(300)==5);   // Turn left (ch13 only half black: still read)
  emptyC8(); run(300);
  set(1246,199,2080,2455,1301,1375); assert(run(300)==2); // STOP
  emptyC8(); run(300);
  cmd("cards?"); cmd("cardtest"); set(155,574,170,2019,1151,171); run(300); cmd("cardtest"); emptyC8(); run(300);
  // orient with the wrong card: refused, direction unchanged
  set(155,574,170,2019,1151,171); run(300); cmd("calcard orient"); emptyC8(); run(300);
  fwdC8(); assert(run(300)==3);
  emptyC8(); run(300);
  // --- back to a normal slot (robot ..CB:98 Forward reading): orient -> normal
  set(169,2065,2667,1189,154,191); run(300); cmd("calcard orient"); emptyC8(); run(300);
  set(169,2065,2667,1189,154,191); assert(run(300)==3);
  emptyC8(); run(300);
  puts("reader OK");
}
