#include "build_id.h"
#include "portable/n02_probe.h"
#include "platform/everdrive_link.h"
#include <genesis.h>
static N02Probe probe;
static uint8_t response[N02_RESPONSE];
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
static void signed_number(int32_t n,u16 x,u16 y)
{ char s[12];intToStr(n,s,11);VDP_drawText(s,x,y); }
int main(bool hardReset)
{
 u32 now,pads=0;u16 old=0,state,budget;uint8_t byte;size_t count;
 (void)hardReset;n02_init(&probe);stackPeak=0;mark_stack();
 VDP_setScreenWidth320();VDP_setScreenHeight224();JOY_setSupport(PORT_1,JOY_SUPPORT_3BTN);
 VDP_drawText("Cryptogenesis N2 USB PROBE",1,1);VDP_drawText("BUILD " BUILD_ID,1,3);
 VDP_drawText("UPTIME VB",1,5);VDP_drawText("HEARTBEAT",1,6);
 VDP_drawText("PAD MASK",1,8);VDP_drawText("PAD EDGES",1,9);
 VDP_drawText("COMPLETED",1,11);VDP_drawText("RX BYTES",1,12);VDP_drawText("TX BYTES",1,13);
 VDP_drawText("LAST CMD",1,15);VDP_drawText("STATUS",1,16);VDP_drawText("PRODUCT",1,17);
 VDP_drawText("ERRORS",1,19);VDP_drawText("PARTIAL",1,20);VDP_drawText("FREE HEAP",1,22);
 VDP_drawText("STACK /2560",1,23);
 VDP_drawText("One boot. No reset or redeploy.",1,25);
 while(TRUE) {
  SYS_doVBlankProcess();now=vtimer;
  state=JOY_readJoypad(JOY_1);if(state & (u16)~old)pads++;old=state;
  n02_expire(&probe,now);
  for(budget=0;budget<16;budget++) {
   if(!everdrive_try_read(&byte))break;
   count=n02_byte(&probe,byte,now,BUILD_ID,response);
   if(count) { everdrive_usb_write(response,(uint16_t)count);break; }
  }
  number(now,17,5);VDP_drawText((now/30u)&1u ? "*" : "+",17,6);
  number(state,17,8);number(pads,17,9);number(probe.completed,17,11);
  number(probe.rx,17,12);number(probe.tx,17,13);number(probe.last_command,17,15);
  number(probe.last_status,17,16);signed_number(probe.product,17,17);
  stackPeak=stack_watermark();number(stackPeak,17,23);
  number(probe.errors,17,19);number(probe.used,17,20);number(MEM_getFree(),17,22);
 }
 return 0;
}
