#include "build_id.h"
#include "portable/n06_link.h"
#include "platform/everdrive_link.h"
#include <genesis.h>
static N06Link probe;
static uint8_t response[N03_FRAME];
static u32 markerEnd;
static u16 stackPeak;
/* Existing target-adapter GCC exception: read SP, preserve 128-byte margin.
 * Excludes SDK startup. Same m68k GCC 13.1.0 mechanism as standalone. */
static void mark_stack(void)
{
 u32 sp;volatile u8 *p;
 __asm__ volatile ("move.l %%sp,%0" : "=d" (sp) : : "memory");
 markerEnd=(sp-128u)&~1u;
 for(p=(volatile u8 *)0xE0FFF600u;(u32)p<markerEnd;p++)*p=0xA7;
}
static u16 stack_watermark(void)
{
 volatile const u8 *p=(volatile const u8 *)0xE0FFF600u;
 while((u32)p<markerEnd && *p==0xA7)p++;
 return (u16)(0xE1000000u-(u32)p);
}
static void number(u32 n,u16 x,u16 y)
{ char s[12];uintToStr(n,s,10);VDP_drawText(s,x,y); }
static uint32_t clock_vb(void) { return vtimer; }
int main(bool hardReset)
{
 u32 now,pads=0;u16 old=0,state,budget;uint8_t byte;size_t count;
 (void)hardReset;n06_init(&probe);stackPeak=0;mark_stack();
 VDP_setScreenWidth320();VDP_setScreenHeight224();JOY_setSupport(PORT_1,JOY_SUPPORT_3BTN);
 VDP_drawText("Cryptogenesis N6 LOCALHOST LAB",1,1);VDP_drawText("BUILD " BUILD_ID,1,3);
 VDP_drawText("UPTIME VB",1,5);VDP_drawText("HEARTBEAT",1,6);
 VDP_drawText("PAD MASK",1,8);VDP_drawText("PAD EDGES",1,9);
 VDP_drawText("COMPLETED",1,11);VDP_drawText("RX BYTES",1,12);VDP_drawText("TX REJECTS",1,13);
 VDP_drawText("LAST CMD",1,15);VDP_drawText("STATUS",1,16);VDP_drawText("SESSION",1,17);
 VDP_drawText("ERRORS",1,19);VDP_drawText("PARTIAL",1,20);VDP_drawText("FREE HEAP",1,22);
 VDP_drawText("STACK /2560",1,23);
 VDP_drawText("KEYGEN VB",1,18);VDP_drawText("JOB / POLICY",1,21);
 VDP_drawText("Disposable laboratory keys only",1,25);
 VDP_drawText("PRODUCT",1,27);
 while(TRUE) {
  SYS_doVBlankProcess();now=vtimer;
  state=JOY_readJoypad(JOY_1);if(state & (u16)~old)pads++;old=state;
  if(probe.job==2) {
   VDP_drawText("CRYPTO BUSY: input polling pauses",1,26);SYS_doVBlankProcess();
   (void)n06_compute(&probe,clock_vb);
   VDP_drawText("READY: USB polling resumed        ",1,26);now=vtimer;
  }
  probe.free_heap=MEM_getFree();probe.stack=stack_watermark();probe.pad_edges=pads;
  n06_tick(&probe,now);
  for(budget=0;budget<64;budget++) {
   if(!everdrive_try_read(&byte))break;
   count=n06_byte(&probe,byte,now,BUILD_ID,response);
   if(count) { if(!everdrive_usb_write(response,N03_FRAME))probe.tx_rejects++;lab_clear(response,sizeof(response));break; }
  }
  VDP_drawText(probe.policy==1 ? "NAMED PUBLIC FIXTURE     " : probe.policy==2 ? "FRESH GENESIS KEY        " : probe.policy==4 ? "NAMED IMPORTED KEY       " : probe.policy==5 ? "FRESH IMPORTED KEY       " : "SESSION EMPTY           ",1,24);
  {char text[12];intToStr(probe.product,text,10);VDP_drawText(text,17,27);}
  number(now,17,5);VDP_drawText((now/30u)&1u ? "*" : "+",17,6);
  number(state,17,8);number(pads,17,9);number(probe.completed,17,11);
  number(probe.rx,17,12);number(probe.tx_rejects,17,13);number(probe.last_command,17,15);
  number(probe.last_status,17,16);number(probe.token,17,17);
  number(probe.keygen_vb,17,18);number(probe.job,17,21);number(probe.policy,28,21);
  stackPeak=stack_watermark();number(stackPeak,17,23);
  number(probe.errors,17,19);number(probe.used,17,20);number(MEM_getFree(),17,22);
 }
 return 0;
}
