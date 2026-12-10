#include "build_id.h"
#include "portable/n10_http.h"
#include "portable/n10_video.h"
#include "platform/everdrive_link.h"
#undef bool
#include <genesis.h>
#define PLOT_BASE 16
static N10Http http;
static N10Video video;
static Plot surface;
static Upload batch;
static uint16_t video_done=1;
static const uint8_t *bulk_source;
static uint32_t pattern_expiry;
static const u16 colors[16]={0x000,0xEC4,0x4AE,0xC6C,0xA64,0,0,0,0,0,0,0,0,0,0,0x4AE};
static const char *scene_names[7]={"TESSERACT","B6 CUBE ORBIT","B6 LATTICE PATCH","REGULAR POLYGON","3D CUBIC GRID","6D CUBE","B6 PATTERN LAB"};
static void video_label(void){
 char text[12];u16 a=0,b=1;
 VDP_drawTextFill(scene_names[video.scene],2,2,36);
 VDP_drawTextFill("",2,3,36);
 if(video.scene==0||video.scene>=4){
  if(video.scene==0){VDP_drawText(video.plane?"X-Y":"X-W",2,3);}
  else{geo_plane((uint16_t)(video.scene==4?3:6),video.plane,&a,&b);VDP_drawText("PLANE",2,3);uintToStr((u32)(a+1),text,1);VDP_drawText(text,8,3);VDP_drawText("-",9,3);uintToStr((u32)(b+1),text,1);VDP_drawText(text,10,3);}
  uintToStr(video.angle,text,1);VDP_drawText(text,14,3);VDP_drawText("/256 TURN",18,3);
 }else if(video.scene==1){
  uintToStr(http.gallery.step,text,1);VDP_drawText("STEP",2,3);VDP_drawText(text,7,3);VDP_drawText("/12",10,3);
  uintToStr(video.selected,text,1);VDP_drawTextEx(BG_A,"VERTEX",TILE_ATTR(PAL1,FALSE,FALSE,FALSE),17,3,CPU);VDP_drawTextEx(BG_A,text,TILE_ATTR(PAL1,FALSE,FALSE,FALSE),24,3,CPU);
 }else if(video.scene==6){
  uintToStr(http.pattern.points,text,1);VDP_drawText(text,2,3);VDP_drawText(http.pattern.mode?"SEED VERTICES":"ACCEPTED POINTS",7,3);
 }else if(video.scene==2)VDP_drawText(video.visible?"61 POINTS / 108 EDGES":"61 POINTS / EDGES HIDDEN",2,3);
 else{uintToStr(http.gallery.sides,text,1);VDP_drawText(text,2,3);VDP_drawText("SIDES",5,3);}
}

static uint8_t response[40],frozen[N10_GALLERY_MAX];
int main(bool hardReset){
    uint32_t now;uint16_t budget,frames=0,index=0,i,total=0;uint8_t byte;bool ready;
    (void)hardReset;n10_init(&http);
    VDP_setScreenWidth320();VDP_setScreenHeight224();
    VDP_drawText("GENESIS GEOMETRY",2,0);VDP_drawText(BUILD_ID,26,0);
    PAL_setPalette(PAL1,colors,CPU);
    plot_init(&surface);upload_init(&batch);
    for(i=0;i<512;i++)VDP_setTileMapXY(BG_B,TILE_ATTR_FULL(PAL1,FALSE,FALSE,FALSE,PLOT_BASE+i),(u16)(4+i%32),(u16)(6+i/32));
    VDP_drawText("PHONE + CRT / ONE 68000 POSE",2,24);
    VDP_drawText("Waiting for browser controls",2,2);
    while(TRUE){
        SYS_doVBlankProcess();DMA_waitCompletion();upload_complete(&batch);now=vtimer;ready=false;n10_tick(&http,now);
        if(!frames)for(budget=0;budget<64;budget++){
            if(!everdrive_try_read(&byte))break;
            if(n10_byte(&http,byte,now,BUILD_ID,response)){ready=true;break;}
        }
        if(ready){
            index=0;frames=1;bulk_source=frozen;
            if(!response[5]&&response[4]==40)pattern_expiry=0;
            if(!response[5]&&response[4]==41){bulk_source=http.pattern.wire;total=http.pattern.length;frames=(uint16_t)(total/16);}
            if(!response[5]&&(response[4]==31||response[4]==34)){n10_geometry_snapshot(&http.geometry,frozen);total=80;frames=5;}
            else if(!response[5]&&(response[4]==32||response[4]==35||response[4]==36)){total=http.gallery.length;for(i=0;i<total;i++)frozen[i]=http.gallery.wire[i];frames=(uint16_t)(total/16);}
        }
        if(pattern_expiry&&(int32_t)(now-pattern_expiry)>=0&&http.video_scene==6){http.pattern.departures_visible=0;http.video_revision++;pattern_expiry=0;}
        if(http.video_revision!=video.revision){n10_video_begin(&video,&http);video_done=0;}
        if(!video_done&&n10_video_step(&video,&surface)){video_done=1;video_label();}
        upload_prepare(&batch,&surface);
        for(i=0;i<batch.count;i++)if(!DMA_queueDma(DMA_VRAM,&batch.snapshot[i*16],(u16)((PLOT_BASE+batch.ids[i])*32),16,2)){upload_retry(&batch,&surface,i);break;}
        if(frames){
            if(!response[5]&&(response[4]==31||response[4]==32||response[4]==34||response[4]==35||response[4]==36||response[4]==41)){
                uint16_t crc,offset=(uint16_t)(index*16);
                response[15]=16;response[16]=(uint8_t)(total>>8);response[17]=(uint8_t)total;
                response[18]=(uint8_t)(offset>>8);response[19]=(uint8_t)offset;
                for(i=0;i<16;i++)response[22+i]=bulk_source[offset+i];
                crc=n03_crc(response,38);response[38]=(uint8_t)(crc>>8);response[39]=(uint8_t)crc;
            }
            everdrive_usb_write(response,40);index++;
            if(index==frames){frames=0;if(response[4]==41&&http.pattern.departures)pattern_expiry=now+90u;}
        }
    }
    return 0;
}
