#include "n02_probe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static N02Probe p;
static uint8_t out[N02_RESPONSE];
static size_t feed(const uint8_t *b,size_t n,uint32_t t)
{ size_t i,r=0;for(i=0;i<n;i++)r=n02_byte(&p,b[i],t,"0123456789ab",out);return r; }
int main(void)
{
 uint8_t m[]={0x4e,0x32,6,4,0,123,1,200};
 uint8_t echo[]={0x4e,0x32,2,3,0,0x80,0xff};
 uint8_t ping[]={0x4e,0x32,1,3,0xff,0x00,0x80};
 uint8_t empty[]={0x4e,0x32,3,0};int a,b;unsigned checks=0;
 const int16_t values[]={-32768,-123,-1,0,1,123,456,32767};
 n02_init(&p);assert(feed(m,8,1)==17);assert(p.product==56088);
 m[4]=0x80;m[5]=0;m[6]=0xff;m[7]=0xff;
 assert(feed(m,8,2)==17);assert(p.product==32768);
 for(a=0;a<8;a++)for(b=0;b<8;b++) {
  uint16_t x=(uint16_t)values[a],y=(uint16_t)values[b];uint32_t expected;
  m[4]=(uint8_t)(x>>8);m[5]=(uint8_t)x;m[6]=(uint8_t)(y>>8);m[7]=(uint8_t)y;
  assert(feed(m,8,3)==17);expected=(uint32_t)((int32_t)values[a]*(int32_t)values[b]);
  assert(out[13]==(uint8_t)(expected>>24) && out[14]==(uint8_t)(expected>>16));
  assert(out[15]==(uint8_t)(expected>>8) && out[16]==(uint8_t)expected);checks++;
 }
 assert(feed(echo,5,10)==0);assert(p.used==5);
 n02_expire(&p,1000);assert(p.used==5);
 assert(feed(echo+5,2,1001)==16);assert(memcmp(out+13,echo+4,3)==0);
 assert(feed(ping,7,1002)==20);assert(memcmp(out+13,"PONG\xff\x00\x80",7)==0);
 assert(feed(echo,5,1003)==0);n02_expire(&p,2803);assert(p.used==0 && p.errors==1);
 assert(feed(empty,4,2804)==25);assert(memcmp(out+13,"0123456789ab",12)==0);
 n02_init(&p);assert(feed(echo,5,0xfffffff0u)==0);n02_expire(&p,1800);assert(!p.used);
 n02_init(&p);m[3]=25;assert(feed(m,4,0)==0);assert(!p.used && p.errors==1);
 puts("N2 portable PASS: signed boundary matrix (64), exact binary echo/PONG, split input, expiry, wrap, bounds");
 (void)checks;return 0;
}
