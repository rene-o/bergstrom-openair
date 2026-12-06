// Bergstrom OpenAir JP3: capture both data lines and inject key frames, on an Arduino Uno (ATmega328P, 16 MHz).
// See docs/WIRING.md (read the warning there first) and docs/PROTOCOL.md.
//
// Pins: D2 <- JP3 pin 2 (red, keys, panel side) through 4.53 kOhm; D3 <- JP3 pin 3 (orange, display) through 4.53 kOhm;
//       D5 -> main-board red (in-line build). Serial 115200 on D0/D1 (USB or a bridge board).
//
// Builds:
//   PARALLEL=0, OUT_OPEN_DRAIN=0 (default): IN-LINE. Panel red is cut; D5 drives the main-board red push-pull and
//     mirrors every edge from D2. A key frame replaces the panel's idle frame in the panel slot (~51 ms after orange).
//     NEVER run this build with the red wire still joined: D5 then holds the line high and blocks the panel.
//   PARALLEL=1, OUT_OPEN_DRAIN=1: listen-only / rollback. D5 is released (and the parallel injection it attempts
//     is ignored by the main board, see WIRING.md "What did not work").
//
// Output: F,<ch>,<t0_us>,<level at t0>,<w1>,<w2>,...  pulse widths (us) after an idle gap >= 2 ms; ch 0 = red, 1 = orange
//         S,<ch>,...   status every 2 s      I,<key>,<n>   own frame sent      O,<0|1>  own frame read back
//         E,<reason>   command refused       V,<version>   start-up
// Input:  K,<up|down|mode|power|power_standby|clock|light>
// Safety: refuses without a fresh orange frame, within 1 s of a panel press or of the previous injection, or when the
//         slot is missed. Watchdog 250 ms. While the Uno resets, the panel is cut off and the AC beeps.
#include <avr/wdt.h>
#include <util/atomic.h>
#include "jp3_logic.h"
struct Chan;
void finish(Chan &k);
// Default releases high: the source of the red pull-up is not yet measured.
// Set to 0 ONLY if the opened-splice measurement finds the pull-up on the panel side.
#ifndef PARALLEL
#define PARALLEL 0
#endif
const uint32_t INJ_MIN_US=36000, INJ_MAX_US=43000;  // ends before the panel reply at ~51 ms
#ifndef OUT_OPEN_DRAIN
#define OUT_OPEN_DRAIN 0
#endif
inline void outputLevel(bool high) {
#if OUT_OPEN_DRAIN
  PORTD &= ~_BV(PD5); // never enable a pull-up or drive high
  if(high) DDRD &= ~_BV(PD5); else DDRD |= _BV(PD5);
#else
  if(high) PORTD |= _BV(PD5); else PORTD &= ~_BV(PD5);
  DDRD |= _BV(PD5);
#endif
}
volatile bool transmitting=false, slotExpected=false;
volatile uint8_t remaining=0, txBit=0, reports=0;
uint8_t tx[6], queuedKey=0;
volatile uint32_t injStart=0, injOrange=0xFFFFFFFF, orangeEnd=0, orangeCount=0, humanAt=0, injectedAt=0, queuedAt=0;
volatile bool haveInjStart=false, haveOrange=false, haveHuman=false, haveInjected=false;
volatile uint8_t failure=0;
volatile uint32_t reportCount[2];
volatile uint32_t d5Edges=0;  // D5 pin changes while released: proves D5 is wired to the red line
ISR(PCINT2_vect) {d5Edges++;}
// Timer1 uses 0.5 us ticks; 208/208/209 ticks per bit = 9600 baud.
ISR(TIMER1_COMPA_vect) {
  ++txBit;
  if(txBit>=61) {
    TIMSK1=0; transmitting=false; outputLevel(PARALLEL || (PIND & _BV(PD2)));
    reportCount[reports++]=orangeCount;
    --remaining;
    queuedAt=micros();
    injectedAt=micros();haveInjected=true;
    return;
  }
  bool high=true;
  if(txBit<60) {uint8_t b=txBit%10;high=b==9 || (b && (tx[txBit/10] & (1<<(b-1))));}
  outputLevel(high);
  OCR1A += (txBit%3==2)?209:208;
}
void startInjection() {
  transmitting=true;slotExpected=false;txBit=0;injStart=micros();haveInjStart=true;injOrange=orangeCount;outputLevel(false);
  TCNT1=0;OCR1A=208;TIFR1=_BV(OCF1A);TIMSK1=_BV(OCIE1A);
}
const char VERSION[] = "0.5.1-jp3-uno-inline-pushpull";
const uint8_t PINS[2] = {2, 3};
const uint32_t GAP_US = 2000;
const uint8_t MAXE = 80;    // longest frame seen so far: 57 edges
const uint8_t SLOTS = 3;    // queued frames per channel
const uint16_t BUCKET[7] = {5, 15, 30, 60, 120, 250, 1000};

struct Frame {
  uint32_t t0;
  uint8_t level, n;
  uint16_t widths[MAXE];
};
struct Chan {
  volatile uint32_t lastUs, edges, minUs, frames, dropped;
  volatile uint16_t lowHist[8], highHist[8];
  volatile int8_t cur;               // slot being filled, -1 = none
  volatile bool full[SLOTS];         // slot complete, waiting to be printed
  uint8_t head;                      // next slot to print
  volatile uint8_t order[SLOTS], nOrder;  // completed slots in arrival order
  Frame slot[SLOTS];
};
Chan ch[2];

// Called with interrupts off.
void finish(Chan &k) {
  if (k.cur < 0) return;
  if (k.slot[k.cur].n > 0) {
    k.full[k.cur] = true;
    k.order[k.nOrder++] = k.cur;
    k.frames++;
  }
  k.cur = -1;
}

void onEdge(uint8_t c) {
  Chan &k = ch[c];
  uint32_t now = micros();
  uint32_t w = now - k.lastUs;
  k.lastUs = now;
  uint8_t level = digitalRead(PINS[c]);
  k.edges++;
  if (w < k.minUs && w > 0) k.minUs = w;
  uint8_t b = 0;
  while (b < 7 && w >= BUCKET[b]) b++;
  if (level) k.lowHist[b]++; else k.highHist[b]++;
  if (w >= GAP_US) {
    finish(k);
    for (uint8_t s = 0; s < SLOTS; s++) {
      if (!k.full[s]) { k.cur = s; k.slot[s].n = 0; k.slot[s].t0 = now; k.slot[s].level = level; return; }
    }
    k.dropped++;
    return;
  }
  if (k.cur >= 0) {
    Frame &f = k.slot[k.cur];
    if (f.n < MAXE) f.widths[f.n++] = w > 65535 ? 65535 : w;
  }
}
void isr0() {
  bool high=PIND & _BV(PD2);
  if(!PARALLEL && !transmitting) {
    // Mirror before capture bookkeeping; typically <10 us from INT0.
    outputLevel(high);
    uint32_t now=micros();
    if(!high && remaining && now-ch[0].lastUs>=GAP_US) {
      const char *reason=jp3::refuse(now,haveOrange,orangeEnd,haveHuman,humanAt,false,0);
      if(reason || !slotExpected || !jp3::slot(now,orangeEnd)) {remaining=0;failure=1;}
      else startInjection();
    }
  }
  onEdge(0);
}
void isr1() { onEdge(1); }

void setup() {
  wdt_enable(WDTO_250MS);
  outputLevel(PARALLEL || (PIND & _BV(PD2)));
  TCCR1A=0;TCCR1B=_BV(CS11);TIMSK1=0;

  for (uint8_t c = 0; c < 2; c++) { pinMode(PINS[c], INPUT); ch[c].minUs = 0xFFFFFFFF; ch[c].lastUs = micros(); ch[c].cur = -1; }
  Serial.begin(115200);
  attachInterrupt(digitalPinToInterrupt(2), isr0, CHANGE);
  attachInterrupt(digitalPinToInterrupt(3), isr1, CHANGE);
  PCMSK2=_BV(PCINT21);PCICR|=_BV(PCIE2);
  Serial.print(F("V,")); Serial.print(VERSION); Serial.println(F(",d2=JP3pin2,d3=JP3pin3"));
}

void printFrames(uint8_t c) {
  Chan &k = ch[c];
  for (;;) {
    noInterrupts();
    if (k.cur >= 0 && k.slot[k.cur].n > 0 && micros() - k.lastUs >= GAP_US) finish(k);
    int8_t s = -1;
    if (k.nOrder) {
      s = k.order[0];
      for (uint8_t i = 1; i < k.nOrder; i++) k.order[i - 1] = k.order[i];
      k.nOrder--;
    }
    interrupts();
    if (s < 0) return;
    Frame &f = k.slot[s];  // full[s] keeps the ISR away from this slot while printing
    uint8_t decoded[13];
    bool own=!c && haveInjStart && (uint32_t(f.t0-injStart)<2000 || uint32_t(injStart-f.t0)<2000);
    bool ok=jp3::decode(f.level,f.widths,f.n,decoded,c?13:6);
    if(own) {Serial.print(F("O,"));Serial.println(ok);}
    if(ok && !own) {
      uint32_t end=f.t0;
      for(uint8_t i=0;i<f.n;i++) end+=f.widths[i];
      ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        if(c) {orangeEnd=end;haveOrange=true;orangeCount++;if(!PARALLEL && remaining && !transmitting) slotExpected=true;}
        else if(decoded[0] || decoded[1] || decoded[2] || decoded[3]) {humanAt=end;haveHuman=true;}
      }
    }
    Serial.print(F("F,")); Serial.print(c); Serial.print(','); Serial.print(f.t0); Serial.print(','); Serial.print(f.level);
    for (uint8_t i = 0; i < f.n; i++) { Serial.print(','); Serial.print(f.widths[i]); }
    Serial.println();
    noInterrupts(); k.full[s] = false; interrupts();
  }
}

void commands() {
  static char line[24];static uint8_t used=0;static bool overflow=false;
  while(Serial.available()) {
    char c=Serial.read();if(c=='\r') continue;
    if(c=='\0') {overflow=true;continue;}
    if(c!='\n') {if(used<sizeof(line)-1) line[used++]=c;else overflow=true;continue;}
    line[used]=0;
    int8_t k=(!overflow && used>2 && line[0]=='K' && line[1]==',')?jp3::key(line+2):-1;
    used=0;overflow=false;
    uint8_t prepared[6];
    if(k>=0) jp3::build(k,prepared); // CRC calculation must not mask edge interrupts.
    const char *reason=0;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      uint32_t now=micros();
      if(k<0) reason="unknown";
      else if(remaining || transmitting || reports) reason="busy";
      else reason=jp3::refuse(now,haveOrange,orangeEnd,haveHuman,humanAt,haveInjected,injectedAt);
      if(!reason) {queuedKey=k;memcpy(tx,prepared,6);queuedAt=now;remaining=2;slotExpected=!PARALLEL && uint32_t(now-orangeEnd)<=54000;}
    }
    if(reason) {Serial.print(F("E,"));Serial.println(reason);}
  }
  uint8_t n,err;uint32_t counts[2];
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if(remaining && !transmitting &&
       jp3::expired(micros(),orangeEnd,queuedAt,slotExpected)) {remaining=0;failure=1;}
    n=reports;for(uint8_t i=0;i<n;i++) counts[i]=reportCount[i];reports=0;
    err=failure;failure=0;
  }
  for(uint8_t i=0;i<n;i++) {Serial.print(F("I,"));Serial.print(jp3::name(queuedKey));Serial.print(',');Serial.println(counts[i]);}
  if(err) Serial.println(F("E,slot_or_safety"));
}
void loop() {
  wdt_reset();
  commands();
#if PARALLEL
  if(remaining && !transmitting) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      uint32_t now=micros(), d=now-orangeEnd;
      if(haveOrange && orangeCount!=injOrange && d>=INJ_MIN_US && d<=INJ_MAX_US &&
         (PIND & _BV(PD2)) && now-ch[0].lastUs>=GAP_US) {
        if(jp3::refuse(now,haveOrange,orangeEnd,haveHuman,humanAt,false,0)) {remaining=0;failure=1;}
        else startInjection();
      }
    }
  }
#endif
  static uint32_t lastStats = 0;
  printFrames(0);
  printFrames(1);
  if (millis() - lastStats < 2000) return;
  lastStats = millis();
  for (uint8_t c = 0; c < 2; c++) {
    Chan &k = ch[c];
    uint32_t e, m, fr, dr; uint16_t lh[8], hh[8];
    noInterrupts();
    e = k.edges; m = k.minUs; fr = k.frames; dr = k.dropped;
    k.edges = 0; k.minUs = 0xFFFFFFFF;
    interrupts();
    for (uint8_t b = 0; b < 8; b++) {
      ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        lh[b] = k.lowHist[b]; hh[b] = k.highHist[b]; k.lowHist[b] = k.highHist[b] = 0;
      }
    }
    Serial.print(F("S,")); Serial.print(c); Serial.print(F(",level=")); Serial.print(digitalRead(PINS[c]));
    Serial.print(F(",edges=")); Serial.print(e); Serial.print(F(",min_us=")); Serial.print(m == 0xFFFFFFFF ? -1L : (long)m);
    Serial.print(F(",low_hist="));
    for (uint8_t b = 0; b < 8; b++) { if (b) Serial.print('/'); Serial.print(lh[b]); }
    Serial.print(F(",high_hist="));
    for (uint8_t b = 0; b < 8; b++) { if (b) Serial.print('/'); Serial.print(hh[b]); }
    Serial.print(F(",frames=")); Serial.print(fr); Serial.print(F(",dropped=")); Serial.print(dr);
    if(!c) {uint32_t d; ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {d=d5Edges;d5Edges=0;} Serial.print(F(",d5_edges=")); Serial.print(d);}
    Serial.println();
  }
}
