#include "build_id.h"
#include "portable/n09_http.h"
#include "platform/everdrive_link.h"
#include <genesis.h>
static N09Http http;
static uint8_t response[40];
static void number(uint32_t n,u16 row){char b[12];uintToStr(n,b,10);VDP_drawText(b,19,row);}
int main(bool hardReset){
 uint16_t budget,previous=0,pad;uint32_t edges=0,now;
 (void)hardReset;n09_init(&http);VDP_setScreenWidth320();VDP_setScreenHeight224();JOY_setSupport(PORT_1,JOY_SUPPORT_3BTN);
 VDP_drawText("Cryptogenesis N9 HTTP SERVER",1,1);VDP_drawText("BUILD " BUILD_ID,1,3);
 VDP_drawText("UPTIME VB",1,5);VDP_drawText("HEARTBEAT",1,6);VDP_drawText("HTTP RESPONSES",1,8);VDP_drawText("GENERATED AT VB",1,9);
 VDP_drawText("PAD MASK",1,11);VDP_drawText("PAD EDGES",1,12);VDP_drawText("USB REQUESTS",1,14);VDP_drawText("ERRORS",1,15);
 VDP_drawText("FREE HEAP",1,17);VDP_drawText("HTTP INPUT",1,19);VDP_drawText("HTTP RESPONSE",1,20);
 VDP_drawText("GET / : live build and uptime",1,23);VDP_drawText("Other paths: ROM-generated 404",1,24);VDP_drawText("Read only. No crypto commands.",1,25);
 while(TRUE){
  uint8_t byte;SYS_doVBlankProcess();now=vtimer;pad=JOY_readJoypad(JOY_1);if(pad&(uint16_t)~previous)edges++;previous=pad;n09_tick(&http,now);
  for(budget=0;budget<64;budget++){
   if(!everdrive_try_read(&byte))break;
   if(n09_byte(&http,byte,now,BUILD_ID,response)){if(!everdrive_usb_write(response,40))http.errors++;break;}
  }
  number(now,5);VDP_drawText((now/30u)&1u?"*":"+",19,6);number(http.http_count,8);number(http.generated_at,9);
  number(pad,11);number(edges,12);number(http.completed,14);number(http.errors,15);number(MEM_getFree(),17);number(http.cursor,19);number(http.response_length,20);
 }
 return 0;
}
