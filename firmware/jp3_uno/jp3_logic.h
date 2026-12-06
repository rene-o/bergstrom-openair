#ifndef JP3_LOGIC_H
#define JP3_LOGIC_H
#include <stdint.h>
#include <string.h>
namespace jp3 {
inline uint16_t crc(const uint8_t *p, uint8_t n) {
  uint16_t c=0xffff;
  while(n--) { c ^= *p++; for(uint8_t i=0;i<8;i++) c=(c>>1)^((c&1)?0xa001:0); }
  return c;
}
inline int8_t key(const char *s) {
  const char *names[]={"up","down","mode","power","power_standby","clock","light"};
  for(uint8_t i=0;i<7;i++) if(!strcmp(s,names[i])) return i;
  return -1;
}
inline const char *name(uint8_t k) {
  switch(k) {case 0:return "up";case 1:return "down";case 2:return "mode";case 3:return "power";case 5:return "clock";case 6:return "light";default:return "power_standby";}
}
// Touch-panel key format (seen 2026-10-26): up 01, down 02, power from standby 03, mode 04, then 00 00 00.
// The ~k k FE 01 frames are the panel forwarding IR-remote keys; the mainboard ignored them from the wire.
// "power" while on: touch code not yet seen, the IR form is kept. clock (0xE0) and light (0x78) exist only
// on the remote, so they use the IR form too (seen 2026-10-26).
inline void build(uint8_t k,uint8_t *p) {
  const uint8_t touch[]={1,2,4,0,3};
  const uint8_t ir[]={0,0,0,0x48,0,0xE0,0x78};
  if(k<5 && k!=3) {p[0]=touch[k];p[1]=p[2]=p[3]=0;}
  else {p[0]=~ir[k];p[1]=ir[k];p[2]=254;p[3]=1;}
  uint16_t c=crc(p,4);p[4]=c;p[5]=c>>8;
}
inline bool slot(uint32_t now,uint32_t end) {uint32_t d=now-end;return d>=49000 && d<=54000;}
inline bool expired(uint32_t now,uint32_t end,uint32_t queued,bool expected) {
  return (expected && uint32_t(now-end)>54000) || uint32_t(now-queued)>400000;
}
inline const char *refuse(uint32_t now,bool orange,uint32_t end,bool human,uint32_t humanAt,bool injected,uint32_t injectedAt) {
  if(!orange || uint32_t(now-end)>500000) return "no_orange";
  if(human && uint32_t(now-humanAt)<1000000) return "panel_busy";
  if(injected && uint32_t(now-injectedAt)<1000000) return "cooldown";
  return 0;
}
// Decode captured edges by sampling 8N1 at bit centres. Final level is idle high.
inline bool decode(uint8_t level,const uint16_t *w,uint8_t n,uint8_t *out,uint8_t count) {
  if(level || !n) return false;
  uint8_t edge=0; uint32_t t=0, start=0;
  for(uint8_t b=0;b<count;b++) {
    out[b]=0;
    for(uint8_t bit=0;bit<9;bit++) {
      uint32_t sample=start+((uint32_t)(3+2*bit)*1000000UL)/19200;
      while(edge<n && t+w[edge]<=sample) {t+=w[edge++];level^=1;}
      uint8_t v=edge==n?1:level;
      if(bit<8) out[b]|=v<<bit; else if(!v) return false;
    }
    if(b+1<count) {
      uint32_t after=start+1000;
      while(edge<n && (t<after || level)) {t+=w[edge++];level^=1;}
      if(level || edge==n) return false;
      start=t;
    }
  }
  return edge==n && crc(out,count-2)==(uint16_t(out[count-1])<<8|out[count-2]);
}
}
#endif
