#include "n03_link.h"
#include <string.h>
static void shift_left(uint8_t *p,uint8_t n)
{ uint8_t i;for(i=0;i<n;i++)p[i]=p[i+1]; }
static int equal_frame(const uint8_t *a,const uint8_t *b)
{ uint8_t i;for(i=0;i<40;i++)if(a[i]!=b[i])return 0;return 1; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0]<<8)|p[1]); }
static uint32_t rd32(const uint8_t *p) { return ((uint32_t)rd16(p)<<16)|rd16(p+2); }
static void wr16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v; }
static void wr32(uint8_t *p,uint32_t v) { wr16(p,(uint16_t)(v>>16));wr16(p+2,(uint16_t)v); }
uint16_t n03_crc(const uint8_t *d,size_t n)
{
 uint16_t c=0xffff;unsigned i;
 while(n--) { c^=(uint16_t)((uint16_t)*d++<<8);for(i=0;i<8;i++)c=(uint16_t)((c&0x8000u) ? ((uint32_t)c<<1)^0x1021u : (uint32_t)c<<1); }
 return c;
}
uint8_t n03_pattern(uint8_t kind,uint16_t i)
{ if(kind==1)return 0;if(kind==2)return (uint8_t)i;if(kind==3)return 0xa5;return (uint8_t)((uint32_t)i*73u+(uint32_t)(i/256u)*19u+41u); }
void n03_init(N03Link *s) { memset(s,0,sizeof(*s));s->chunk=16; }
static void clear_object(N03Link *s)
{ memset(s->object,0,sizeof(s->object));s->active=0;s->ready=0;s->cursor=0;s->total=0;s->kind=0;s->expired=0; }
void n03_tick(N03Link *s,uint32_t now)
{
 if(s->used && ((uint32_t)(now-s->last_byte)>=N03_PARSE_VB || (uint32_t)(now-s->search_start)>=N03_PARSE_VB)) {
  s->used=0;s->discarded=0;s->errors++;
 }
 if(s->active && (uint32_t)(now-s->progress)>=N03_OBJECT_VB) { clear_object(s);s->expired=1;s->errors++; }
 if(s->token && (uint32_t)(now-s->session_at)>=N03_SESSION_VB) { clear_object(s);s->token=0;s->cached=0;s->errors++; }
}
static uint8_t dispatch(N03Link *s,const uint8_t *r,uint32_t now,const char *build,uint8_t *o)
{
 uint8_t cmd=r[4],kind=r[14],len=r[15],status=0;uint16_t total=rd16(r+16),offset=rd16(r+18),i,n;
 uint32_t id=rd32(r+6),token=rd32(r+10);int sequence=0;
 memset(o,0,40);o[0]=0xc3;o[1]=0x5a;o[2]=1;o[3]=2;o[4]=cmd;
 memcpy(o+6,r+6,4);wr32(o+10,s->token);o[14]=kind;memcpy(o+16,r+16,4);
 if(r[2]!=1 || r[3]!=1 || cmd<1 || cmd>9) {status=2;goto done;}
 if(r[5] || len>16 || r[20] || r[21]) {status=1;goto done;}
 for(i=len;i<16;i++)if(r[22+i]) {status=1;goto done;}
 /* Exact replay of the immediately preceding request is mutation-free. */
 if(s->cached && id==s->last_id && equal_frame(r,s->previous) && (token==s->token || cmd==1)) {
  memcpy(o,s->reply,40);s->session_at=now;return 0xff;
 }
 if(cmd==1) {
  uint32_t fresh=rd32(r+22);
  if(id!=1 || token || kind || total || offset || len!=5 || !fresh || r[26]<1 || r[26]>16) {status=1;goto done;}
  if(fresh==s->token) {status=3;goto done;}
  clear_object(s);s->token=fresh;s->chunk=r[26];s->cached=0;s->last_id=0;
  wr32(o+10,fresh);o[15]=5;o[22]=s->chunk;wr16(o+23,0x03fe);wr16(o+25,1632);sequence=1;
 } else {
  if(!s->token || token!=s->token) {status=3;goto done;}
  if(id==0 || id==0xffffffffu || id!=s->last_id+1u) {status=4;goto done;}
  sequence=1;
  if(cmd==8) {
   if(len || total || offset || kind>2) {status=1;goto done;}
   if(kind==0) {o[15]=16;wr32(o+22,s->completed+1u);wr32(o+26,now);wr32(o+30,s->errors);wr32(o+34,s->tx_rejects);}
   if(kind==1) {
    o[15]=16;wr16(o+22,s->free_heap);wr16(o+24,s->stack);o[26]=s->active;o[27]=s->ready;o[28]=s->chunk;o[29]=s->used;
    wr16(o+30,s->total);wr16(o+32,s->cursor);wr32(o+34,s->pad_edges);
   }
   if(kind==2) {o[15]=12;for(i=0;i<12;i++)o[22+i]=(uint8_t)build[i];}
  } else if(cmd==9) {
   if(kind || total || offset) {status=1;goto done;}
   o[15]=len;memcpy(o+22,r+22,len);
  } else if(cmd==7) {
   if(len || kind || total || offset) {status=1;goto done;}clear_object(s);
  } else if(cmd==2 || cmd==5) {
   if(len || kind<1 || kind>4 || total<1 || total>1632 || offset) {status=1;goto done;}
   if(s->active) {status=5;goto done;}
   clear_object(s);s->active=(uint8_t)(cmd==2 ? 1 : 2);s->kind=kind;s->total=total;s->progress=now;
  } else {
   if(s->expired) {status=8;goto done;}
   if(kind!=s->kind || total!=s->total || !s->active || offset!=s->cursor) {status=6;goto done;}
   if(cmd==3) {
    if(s->active!=1 || !len || len>s->chunk || offset>total || len>(uint16_t)(total-offset)) {status=6;goto done;}
    for(i=0;i<len;i++)if(r[22+i]!=n03_pattern(kind,(uint16_t)(offset+i))) {wr16(o+18,(uint16_t)(offset+i));status=7;goto done;}
    memcpy(s->object+offset,r+22,len);s->cursor=(uint16_t)(s->cursor+len);s->progress=now;
   } else if(cmd==4) {
    if(len || s->active!=1 || s->cursor!=total) {status=6;goto done;}
    for(i=0;i<total;i++)if(s->object[i]!=n03_pattern(kind,i)) {wr16(o+18,i);status=7;goto done;}
    s->ready=1;s->active=0;
   } else if(cmd==6) {
    if(len || s->active!=2 || offset>=total) {status=6;goto done;}
    n=(uint16_t)(total-offset);if(n>s->chunk)n=s->chunk;o[15]=(uint8_t)n;
    for(i=0;i<n;i++)o[22+i]=n03_pattern(kind,(uint16_t)(offset+i));
    s->cursor=(uint16_t)(s->cursor+n);s->progress=now;
    if(s->cursor==total) {s->active=0;s->ready=1;}
   }
  }
 }
 done:
 o[5]=status;
 if(status) {s->errors++;o[15]=0;memset(o+22,0,16);}
 wr16(o+38,n03_crc(o,38));
 if(sequence) {
  s->last_id=id;s->cached=1;memcpy(s->previous,r,40);memcpy(s->reply,o,40);s->completed++;s->session_at=now;
 }
 s->last_command=cmd;s->last_status=status;return status;
}
int n03_byte(N03Link *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40])
{
 n03_tick(s,now);s->rx++;
 if(!s->used)s->search_start=now;
 s->input[s->used++]=byte;s->last_byte=now;
 /* Slide over garbage with a strict finite bound of one frame per byte. */
 while(s->used>=2 && (s->input[0]!=0xc3 || s->input[1]!=0x5a)) {
  s->used--;shift_left(s->input,s->used);s->discarded++;
  if(s->discarded>=4096) {s->used=0;s->discarded=0;s->errors++;break;}
 }
 if(s->used<40)return 0;
 if(n03_crc(s->input,38)!=rd16(s->input+38)) {
  shift_left(s->input,39);s->used=39;s->errors++;s->discarded++;return 0;
 }
 s->used=0;s->discarded=0;dispatch(s,s->input,now,build,out);return 1;
}
