#include "n02_probe.h"
#include <string.h>
static void be32(uint8_t *d,uint32_t n)
{ d[0]=(uint8_t)(n>>24);d[1]=(uint8_t)(n>>16);d[2]=(uint8_t)(n>>8);d[3]=(uint8_t)n; }
static int32_t signed16(const uint8_t *s)
{ uint32_t n=((uint32_t)s[0]<<8)|s[1];return n>=32768u ? (int32_t)n-65536 : (int32_t)n; }
void n02_init(N02Probe *p) { memset(p,0,sizeof(*p)); }
void n02_expire(N02Probe *p,uint32_t now)
{ if(p->used && (uint32_t)(now-p->last_byte)>=N02_DEADLINE) { p->used=0;p->errors++; } }
size_t n02_byte(N02Probe *p,uint8_t byte,uint32_t now,const char *build,uint8_t out[N02_RESPONSE])
{
 uint8_t cmd,len,status=0,n=0;uint8_t *d=out+13;size_t k;
 n02_expire(p,now);p->rx++;
 if((p->used==0 && byte!=0x4e) || (p->used==1 && byte!=0x32)) {
  p->used=0;p->errors++;return 0;
 }
 p->bytes[p->used++]=byte;p->last_byte=now;
 if(p->used<4)return 0;
 cmd=p->bytes[2];len=p->bytes[3];
 if(len>N02_MAX) { p->used=0;p->errors++;return 0; }
 if(p->used<(uint8_t)(4+len))return 0;
 switch(cmd) {
 case 1: memcpy(d,"PONG",4);memcpy(d+4,p->bytes+4,len);n=(uint8_t)(len+4);break;
 case 2: memcpy(d,p->bytes+4,len);n=len;break;
 case 3:
  if(len) {status=1;break;}
  for(k=0;k<12 && build[k];k++)d[k]=(uint8_t)build[k];
  n=(uint8_t)k;break;
 case 4: case 5:
  if(len) {status=1;break;}
  be32(d,cmd==4 ? p->completed+1u : now);n=4;break;
 case 6:
  if(len!=4) {status=1;break;}
  p->product=signed16(p->bytes+4)*signed16(p->bytes+6);
  be32(d,(uint32_t)p->product);n=4;break;
 default:status=1;break;
 }
 p->used=0;p->completed++;p->last_command=cmd;p->last_status=status;
 if(status)p->errors++;
 out[0]=0x4e;out[1]=0x32;out[2]=cmd;out[3]=status;out[4]=n;
 be32(out+5,p->completed);be32(out+9,now);
 p->tx+=(uint32_t)(13+n);return (size_t)(13+n);
}
