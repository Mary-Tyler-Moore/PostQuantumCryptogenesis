#include "n04_link.h"
#include "m05_fixtures.h"
#include <string.h>
static void shift_left(uint8_t *p,uint8_t n)
{ uint8_t i;for(i=0;i<n;i++)p[i]=p[i+1];p[n]=0; }
static int equal_frame(const uint8_t *a,const uint8_t *b)
{ uint8_t i;for(i=0;i<40;i++)if(a[i]!=b[i])return 0;return 1; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0]<<8)|p[1]); }
static uint32_t rd32(const uint8_t *p) { return ((uint32_t)rd16(p)<<16)|rd16(p+2); }
static void wr16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v; }
static void wr32(uint8_t *p,uint32_t v) { wr16(p,(uint16_t)(v>>16));wr16(p+2,(uint16_t)v); }
static void clear_keys(N04Link *s)
{
 lab_clear(s->seeds,sizeof(s->seeds));lab_clear(s->ek,sizeof(s->ek));lab_clear(s->dk,sizeof(s->dk));
 lab_clear(&s->workspace,sizeof(s->workspace));lab_clear(s->previous,40);lab_clear(s->reply,40);
 s->cached=0;s->handle=0;s->active=0;s->ready=0;s->cursor=0;s->total=0;s->kind=0;
 s->policy=0;s->job=0;s->seed_cursor=0;s->expired=0;s->selftest=0;s->keygen_vb=0;
}
void n04_init(N04Link *s) { lab_clear(s,sizeof(*s));s->chunk=16; }
void n04_tick(N04Link *s,uint32_t now)
{
 if(s->used && ((uint32_t)(now-s->last_byte)>=N03_PARSE_VB || (uint32_t)(now-s->search_start)>=N03_PARSE_VB)) {
  s->used=0;s->discarded=0;lab_clear(s->input,40);s->errors++;
 }
 if(s->job==1 && (uint32_t)(now-s->progress)>=N03_PARSE_VB) {clear_keys(s);lab_clear(s->input,40);s->used=0;s->errors++;}
 if(s->active && (uint32_t)(now-s->progress)>=N03_OBJECT_VB) {clear_keys(s);lab_clear(s->input,40);s->used=0;s->expired=1;s->errors++;}
 if(s->token && (uint32_t)(now-s->session_at)>=N03_SESSION_VB) {clear_keys(s);lab_clear(s->input,40);s->used=0;s->token=0;s->errors++;}
}
int n04_compute(N04Link *s,uint32_t (*clock_vb)(void))
{
 uint8_t test;uint32_t began;
 if(s->job!=2)return 0;
 s->job=3;test=(uint8_t)(s->policy==3);
 /* These exact arrays, never fixture answers, are the download source. */
 began=clock_vb ? clock_vb() : 0;
 lab_keygen(s->ek,s->dk,s->seeds,s->seeds+32,&s->workspace);
 s->keygen_vb=clock_vb ? clock_vb()-began : 0;
 lab_clear(s->seeds,64);s->seed_cursor=0;s->executed++;
 if(test) {
  s->selftest=(uint8_t)(lab_compare(s->ek,m05_fixtures[0].ek,800)==800 && lab_compare(s->dk,m05_fixtures[0].dk,1632)==1632 ? 1 : 2);
  lab_clear(s->ek,800);lab_clear(s->dk,1632);s->handle=0;s->ready=0;
 } else s->ready=1;
 s->job=4;return 1;
}
static void queue_job(N04Link *s)
{ s->serial++;if(!s->serial)s->serial++;s->handle=s->serial;s->job=2;s->keygen_vb=0; }
static void dispatch(N04Link *s,const uint8_t *r,uint32_t now,const char *build,uint8_t *o)
{
 uint8_t cmd=r[4],kind=r[14],len=r[15],status=0;uint16_t total=rd16(r+16),offset=rd16(r+18),i,n;
 uint32_t id=rd32(r+6),token=rd32(r+10);int sequence=0;
 memset(o,0,40);o[0]=0xc3;o[1]=0x5a;o[2]=1;o[3]=2;o[4]=cmd;
 memcpy(o+6,r+6,4);wr32(o+10,s->token);o[14]=kind;memcpy(o+16,r+16,4);
 if(r[2]!=1 || r[3]!=1 || cmd<1 || cmd>14 || (cmd>=2 && cmd<=4)) {status=2;goto done;}
 if(r[5] || len>16 || r[20] || r[21]) {status=1;goto done;}
 for(i=len;i<16;i++)if(r[22+i]) {status=1;goto done;}
 if(s->cached && id==s->last_id && equal_frame(r,s->previous) && (token==s->token || cmd==1)) {
  memcpy(o,s->reply,40);s->session_at=now;return;
 }
 if(cmd==1) {
  uint32_t fresh=rd32(r+22);
  if(id!=1 || token || kind || total || offset || len!=5 || !fresh || r[26]<1 || r[26]>16) {status=1;goto done;}
  if(fresh==s->token) {status=3;goto done;}
  clear_keys(s);s->token=fresh;s->chunk=r[26];s->last_id=0;
  wr32(o+10,fresh);o[15]=5;o[22]=s->chunk;wr16(o+23,N04_CAPABILITIES);wr16(o+25,1632);sequence=1;
 } else {
  if(!s->token || token!=s->token) {status=3;goto done;}
  if(!id || id==0xffffffffu || id!=s->last_id+1u) {status=4;goto done;}
  sequence=1;
  if(cmd==8) {
   if(len || total || offset || kind>3) {status=1;goto done;}
   if(kind==0) {o[15]=16;wr32(o+22,s->completed+1u);wr32(o+26,now);wr32(o+30,s->errors);wr32(o+34,s->tx_rejects);}
   if(kind==1) {
    o[15]=16;wr16(o+22,s->free_heap);wr16(o+24,s->stack);o[26]=s->active;o[27]=s->ready;o[28]=s->chunk;o[29]=s->used;
    wr16(o+30,s->total);wr16(o+32,s->cursor);wr32(o+34,s->pad_edges);
   }
   if(kind==2) {o[15]=12;for(i=0;i<12;i++)o[22+i]=(uint8_t)build[i];}
   if(kind==3) {
    o[15]=16;wr32(o+22,s->handle);wr32(o+26,s->keygen_vb);wr32(o+30,s->executed);
    o[34]=s->job;o[35]=s->policy;o[36]=s->seed_cursor;o[37]=s->selftest;
   }
  } else if(cmd==9) {
   if(kind || total || offset) {status=1;goto done;}o[15]=len;memcpy(o+22,r+22,len);
  } else if(cmd==7) {
   if(len || kind || total || offset) {status=1;goto done;}clear_keys(s);
  } else if(cmd==10 || cmd==14 || cmd==11) {
   if(kind || total || offset || (cmd==10 ? (len!=1 || r[22]>1) : len!=0)) {status=1;goto done;}
   if(s->job==2 || s->job==3) {status=5;goto done;}
   clear_keys(s);s->progress=now;
   if(cmd==11) {s->policy=2;s->job=1;}
   else {
    uint8_t fixture=cmd==14 ? 0 : r[22];
    memcpy(s->seeds,m05_fixtures[fixture].d,32);memcpy(s->seeds+32,m05_fixtures[fixture].z,32);
    s->policy=(uint8_t)(cmd==14 ? 3 : 1);s->seed_cursor=64;queue_job(s);
    if(cmd==14)s->handle=0;
    o[15]=4;wr32(o+22,s->handle);
   }
  } else if(cmd==12) {
   if(s->job!=1 || s->policy!=2 || kind || total!=64 || offset!=s->seed_cursor || !len || len>s->chunk || offset>64 || len>(uint16_t)(64-offset)) {status=6;goto done;}
   memcpy(s->seeds+offset,r+22,len);s->seed_cursor=(uint8_t)(s->seed_cursor+len);s->progress=now;
  } else if(cmd==13) {
   if(kind || total || offset || len || s->job!=1 || s->seed_cursor!=64 || s->policy!=2) {status=6;goto done;}
   queue_job(s);o[15]=4;wr32(o+22,s->handle);
  } else if(cmd==5 || cmd==6) {
   uint16_t expected=kind==10 ? 800 : 1632;
   if(len!=4 || (kind!=10 && kind!=11) || total!=expected || !s->ready || !s->handle || rd32(r+22)!=s->handle || s->job!=4) {status=6;goto done;}
   if(kind==11 && s->policy!=1) {status=9;goto done;}
   if(cmd==5) {
    if(offset || s->active) {status=6;goto done;}
    s->active=2;s->kind=kind;s->total=total;s->cursor=0;s->progress=now;
   } else {
    const uint8_t *source=kind==10 ? s->ek : s->dk;
    if(s->active!=2 || kind!=s->kind || total!=s->total || offset!=s->cursor || offset>=total) {status=6;goto done;}
    n=(uint16_t)(total-offset);if(n>s->chunk)n=s->chunk;o[15]=(uint8_t)n;
    memcpy(o+22,source+offset,n);s->cursor=(uint16_t)(s->cursor+n);s->progress=now;
    if(s->cursor==total)s->active=0;
   }
  }
 }
 done:
 o[5]=status;
 if(status) {s->errors++;o[15]=0;memset(o+22,0,16);}
 wr16(o+38,n03_crc(o,38));
 if(sequence) {
  s->last_id=id;s->completed++;s->session_at=now;
  if(cmd==12) {lab_clear(s->previous,40);lab_clear(s->reply,40);s->cached=0;}
  else {s->cached=1;memcpy(s->previous,r,40);memcpy(s->reply,o,40);}
 }
 s->last_command=cmd;s->last_status=status;
}
int n04_byte(N04Link *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40])
{
 n04_tick(s,now);s->rx++;
 if(!s->used)s->search_start=now;
 s->input[s->used++]=byte;s->last_byte=now;
 while(s->used>=2 && (s->input[0]!=0xc3 || s->input[1]!=0x5a)) {
  s->used--;shift_left(s->input,s->used);s->discarded++;
  if(s->discarded>=4096) {s->used=0;s->discarded=0;lab_clear(s->input,40);s->errors++;break;}
 }
 if(s->used<40)return 0;
 if(n03_crc(s->input,38)!=rd16(s->input+38)) {
  shift_left(s->input,39);s->used=39;s->errors++;s->discarded++;return 0;
 }
 s->used=0;s->discarded=0;dispatch(s,s->input,now,build,out);lab_clear(s->input,40);return 1;
}
