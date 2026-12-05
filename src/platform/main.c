#include "portable/probe.h"
#include "portable/scenes.h"
#include <genesis.h>
#include "build_id.h"
#define PLOT_BASE 16
static Plot surface;
static Upload batch;
static Scene scene;
static const char *names[SCENE_COUNT]={"CLIPPED LINES","SCATTERED POINTS","DENSE LINES","QUEUE SATURATION","PENDING VIEW SWITCHES"};
static const u16 colors[16]={0x000,0xEE0,0x08E,0xEEE,0,0,0,0,0,0,0,0,0,0,0,0};
static u16 menu=1,selection=0,done=0,ready=0,cursor=0,uiDirty=1,hasScene=0;
static s16 cx=128,cy=64;
static u8 under[17];
static u32 started,bytes=0,elapsed=0,lastPoll=0,inputAt=0;
static u16 peak=0,back=0,gap=0,response=0,failures=0,inputPending=0;
static u32 markerEnd;
static u16 stackPeak;
/* Target-only GCC extension: read SP to mark unused reserved stack safely.
 * Leave 128 bytes below the current frame untouched. SDK startup is excluded. */
static void mark_stack(void)
{
    u32 sp; volatile u8 *p;
    __asm__ volatile ("move.l %%sp,%0" : "=d" (sp) : : "memory");
    markerEnd=(sp-128u)&~1u;
    for(p=(volatile u8 *)0xE0FFF600u;(u32)p<markerEnd;p++) *p=0xA7;
}
static u16 stack_watermark(void)
{
    volatile const u8 *p=(volatile const u8 *)0xE0FFF600u;
    while((u32)p<markerEnd && *p==0xA7) p++;
    return (u16)(0xE1000000u-(u32)p);
}
static void number(u32 v,u16 x,u16 y,u16 width)
{
    char s[12]; uintToStr(v,s,1); VDP_drawTextFill(s,x,y,width);
}
static void signed_number(s16 v,u16 x,u16 y)
{
    char s[12]; intToStr(v,s,1); VDP_drawTextFill(s,x,y,5);
}
static void erase_cursor(void)
{
    s16 i; u16 n=0;
    if(!cursor) return;
    for(i=-4;i<=4;i++) plot_point(&surface,(s16)(cx+i),cy,under[n++]);
    for(i=-4;i<=4;i++) if(i) plot_point(&surface,cx,(s16)(cy+i),under[n++]);
    cursor=0;
}
static void draw_cursor(void)
{
    s16 i; u16 n=0;
    for(i=-4;i<=4;i++) { under[n++]=plot_get(&surface,(u16)(cx+i),(u16)cy); plot_point(&surface,(s16)(cx+i),cy,3); }
    for(i=-4;i<=4;i++) if(i) { under[n++]=plot_get(&surface,(u16)cx,(u16)(cy+i)); plot_point(&surface,cx,(s16)(cy+i),3); }
    cursor=1;
}
static u16 portability_ok(void) { return (u16)(probe_self_test() && probe_word_alignment()==2); }
static void heading(void)
{
    VDP_drawText("Cryptogenesis / Plotter",1,0);
    VDP_drawText("BUILD " BUILD_ID,1,1);
}
static void show_menu(void)
{
    u16 i;
    menu=1;
    /* Hide Plane B without invalidating its map or queued source snapshots. */
    for(i=1;i<=3;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);
    heading();
    VDP_drawText("Display tests",7,4);
    for(i=0;i<SCENE_COUNT;i++) VDP_drawText(names[i],6,(u16)(7+i*2));
    VDP_drawText("UP/DOWN select   A execute",2,20);
    VDP_drawText("B return to plot   C next",2,22);
    VDP_drawText("START menu / resume",2,24);
    VDP_drawText(portability_ok() ? "M0-PACK-1: PASS" : "M0-PACK-1: FAIL",2,26);
}
static void menu_marker(void)
{
    u16 i;
    for(i=0;i<SCENE_COUNT;i++) VDP_drawText(i==selection ? ">" : " ",3,(u16)(7+i*2));
}
static void show_plot(void)
{
    menu=0; uiDirty=1; PAL_setPalette(PAL1,colors,CPU);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);
    heading();
    VDP_drawText(names[selection],1,2);
    VDP_drawText("CUR X",1,3); VDP_drawText("Y",15,3);
    VDP_drawText("STACK",1,4); VDP_drawText("/2560",12,4); VDP_drawText("FREE",22,4);
    VDP_drawText("Y",1,12);
    VDP_drawText("X -128..127  Y -63..64  1px/unit",2,21);
    VDP_drawText("Q",1,22); VDP_drawText("PEAK",7,22); VDP_drawText("BMAX",17,22);
    VDP_drawText("BYTES",1,23); VDP_drawText("FRAMES",17,23);
    VDP_drawText("ACK",1,24); VDP_drawText("GAP",12,24); VDP_drawText("FAIL",24,24);
    VDP_drawText("A rerun B menu C view START menu",1,26);
    VDP_drawText("D-pad: move cursor after READY",1,27);
}
static void begin_scene(u16 id)
{
    hasScene=1;selection=id; cursor=0; cx=128;cy=64;
    scene_begin(&scene,&surface,id); upload_init(&batch);
    bytes=0; elapsed=0; peak=0; back=512; done=0;ready=0;
    gap=0;response=0;failures=0; started=vtimer;
    show_plot();
}
static void status(void)
{
    u16 used=stack_watermark(); if(used>stackPeak) stackPeak=used;
    number(stackPeak,7,4,4);number(MEM_getFree(),27,4,5);
    signed_number((s16)(cx-128),7,3); signed_number((s16)(64-cy),17,3);
    number(batch.count,3,22,3); number(peak,12,22,3); number(back,22,22,3);
    number(bytes,7,23,8); number(elapsed,24,23,10);
    number(response,5,24,5); number(gap,16,24,5); number(failures,29,24,5);
    VDP_drawTextFill(ready ? "READY / counters held" : done ? "DRAINING" : "DRAWING",1,25,37);
}
int main(bool hardReset)
{
    u16 old=0,state,pressed,i,n; u32 now,dt;
    (void)hardReset;
    /* SGDK soft reset can retain C globals. Reset application state explicitly. */
    menu=1;selection=0;done=0;ready=0;cursor=0;uiDirty=1;hasScene=0;
    bytes=0;elapsed=0;peak=0;back=0;gap=0;response=0;failures=0;inputPending=0;
    stackPeak=0;mark_stack();
    VDP_setScreenWidth320();VDP_setScreenHeight224();
    JOY_setSupport(PORT_1,JOY_SUPPORT_3BTN);
    /* Fail closed if a future SDK configuration moves any required allocation. */
    if(VDP_getBGAAddress()!=0xE000 || VDP_getBGBAddress()!=0xC000 ||
       VDP_getWindowAddress()!=0xD000 || VDP_getHScrollTableAddress()!=0xF000 ||
       VDP_getSpriteListAddress()!=0xF400 || TILE_FONT_INDEX!=1440 || planeWidth!=64 || planeHeight!=32) {
        VDP_drawText("M1 VRAM CONFIG FAIL",2,8); while(TRUE) SYS_doVBlankProcess();
    }
    plot_init(&surface);upload_init(&batch);scene.id=0;scene.step=0;scene.batches=0;
    /* Pixel tiles 16..527, 0x0200..0x41FF. Plane B at cell (4,5). */
    for(i=0;i<512;i++) VDP_setTileMapXY(BG_B,TILE_ATTR_FULL(PAL1,FALSE,FALSE,FALSE,PLOT_BASE+i),(u16)(4+i%32),(u16)(5+i/32));
    show_menu();menu_marker();lastPoll=vtimer;
    while(TRUE) {
        SYS_doVBlankProcess(); DMA_waitCompletion();
        now=vtimer;
        if(!ready) bytes+=(u32)batch.count*32u;
        upload_complete(&batch);
        if(inputPending) { dt=now-inputAt; if(dt>response) response=(u16)(dt>65535 ? 65535 : dt); inputPending=0; }
        dt=now-lastPoll;lastPoll=now;if(dt>gap) gap=(u16)(dt>65535 ? 65535 : dt);
        state=JOY_readJoypad(JOY_1);pressed=state & (u16)~old;old=state;
        if(pressed) { inputAt=now;inputPending=1; }
        if(menu) {
            if(pressed&BUTTON_UP) { selection=(u16)((selection+SCENE_COUNT-1)%SCENE_COUNT);menu_marker(); }
            if(pressed&(BUTTON_DOWN|BUTTON_C)) { selection=(u16)((selection+1)%SCENE_COUNT);menu_marker(); }
            if(pressed&BUTTON_A) begin_scene(selection);
            else if(pressed&(BUTTON_B|BUTTON_START)) { if(hasScene) { selection=scene.id;show_plot(); } else begin_scene(selection); }
        } else if(pressed&(BUTTON_B|BUTTON_START)) { show_menu();menu_marker(); }
        else if(pressed&BUTTON_C) begin_scene((u16)((selection+1)%SCENE_COUNT));
        else if(pressed&BUTTON_A) begin_scene(selection);
        else if(ready && !menu && (state&BUTTON_DIR)) {
            erase_cursor();
            if((state&BUTTON_LEFT) && cx>4) cx--;
            if((state&BUTTON_RIGHT) && cx<251) cx++;
            if((state&BUTTON_UP) && cy>4) cy--;
            if((state&BUTTON_DOWN) && cy<123) cy++;
            draw_cursor();
        }
        if(!menu && !done) done=(u16)scene_step(&scene,&surface);
        if(!menu && done && selection==0 && !cursor) draw_cursor();
        n=plot_pending(&surface); if(n>back) back=n;
        if(!menu && !ready && done && !n) {
            /* Entire initial image, including demo cursor, has reached VRAM. */
            elapsed=vtimer-started;ready=1;uiDirty=1;
        }
        upload_prepare(&batch,&surface);
        if(batch.count>peak) peak=batch.count;
        for(i=0;i<batch.count;i++) {
            if(!DMA_queueDma(DMA_VRAM,&batch.snapshot[i*16],(u16)((PLOT_BASE+batch.ids[i])*32),16,2)) {
                failures++; upload_retry(&batch,&surface,i);break;
            }
        }
        scene_queued(&scene,&surface,&batch);
        if(!menu && (uiDirty || pressed || (state&BUTTON_DIR) || !(now&7))) { status();uiDirty=0; }
    }
    return 0;
}
