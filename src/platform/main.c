#include "portable/probe.h"
#include "portable/scenes.h"
#include "portable/geometry_draw.h"
#include <genesis.h>
#include "build_id.h"
#define PLOT_BASE 16
static Plot surface;
static Plot drawing; /* M2 renders privately; publish only final differing tiles. */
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
/* view: 0=M1 tests, 1=lattice, 2=cube, 3=timing. menu 2=root,1=tests. */
static u16 view=0,rootChoice=0,focus=0,kind=2,angle=0,plane=0,running=0;
static u16 requested=1,stage=0,work=0,poseKind=2,poseAngle=0,posePlane=0;
static u16 timingShown=0,timingDone=0,timingCancel=0;
static u32 settledAt,bench[5],timerValidation,drainStarted,drainFrames;
static Mesh mesh;
static Projection projected;
static Lattice lattice,poseLattice;
static const char *rootNames[4]={"Lattice","Cube","Display tests","6D timing"};
static const char *objectNames[3]={"3D CUBIC GRID","4D TESSERACT","6D CUBE"};
static const char *focusNames[5]={"POINT","B1","B2","SCALE","SAME LATTICE"};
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
    VDP_drawText(view ? "Cryptogenesis / Geometry" : "Cryptogenesis / Plotter",1,0);
    VDP_drawText("BUILD " BUILD_ID,1,1);
}
static void root_menu(void);
static void geometry_screen(void);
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
}
static void menu_marker(void)
{
    u16 i;
    for(i=0;i<SCENE_COUNT;i++) VDP_drawText(i==selection ? ">" : " ",3,(u16)(7+i*2));
}
static void show_plot(void)
{
    if(view) { geometry_screen();return; }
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
    view=0;hasScene=1;selection=id; cursor=0; cx=128;cy=64;
    scene_begin(&scene,&surface,id); upload_init(&batch);
    bytes=0; elapsed=0; peak=0; back=512; done=0;ready=0;
    gap=0;response=0;failures=0; started=vtimer;
    show_plot();
}
static void status(void)
{
    u16 used=stack_watermark(); if(used>stackPeak) stackPeak=used;
    number(stackPeak,7,4,4);number(MEM_getFree(),27,4,5);
    if(!view) { signed_number((s16)(cx-128),7,3); signed_number((s16)(64-cy),17,3); }
    number(batch.count,3,22,3); number(peak,12,22,3); number(back,22,22,3);
    number(bytes,7,23,8); number(elapsed,24,23,10);
    if(view) { VDP_drawText("DRN",29,22);number(drainFrames,33,22,5); }
    number(response,5,24,5); number(gap,16,24,5); number(failures,29,24,5);
    VDP_drawTextFill(ready ? "READY / counters held" : done ? "DRAINING" : "DRAWING",1,25,37);
}
static void root_menu(void)
{
    u16 i;menu=2;
    for(i=1;i<=3;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);
    VDP_drawText("Cryptogenesis",1,0);VDP_drawText("BUILD " BUILD_ID,1,1);
    VDP_drawText("Geometry and Plotter",6,4);
    for(i=0;i<4;i++) { VDP_drawText(rootNames[i],6,(u16)(7+i*2));VDP_drawText(i==rootChoice ? ">" : " ",3,(u16)(7+i*2)); }
    VDP_drawText("UP/DOWN select A enter B resume",1,22);
}
static void geometry_screen(void)
{
    menu=0;uiDirty=1;PAL_setPalette(PAL1,colors,CPU);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);heading();
    if(view==1) {
        VDP_drawText(poseLattice.triangular ? "TRIANGULAR SEED" : "SQUARE SEED",1,2);
        VDP_drawText(focusNames[focus],23,2);
        VDP_drawText("i",1,3);signed_number(poseLattice.i,3,3);
        VDP_drawText("j",10,3);signed_number(poseLattice.j,12,3);
        VDP_drawText("SAME",20,3);number(poseLattice.equivalent,25,3,1);
        VDP_drawText("ZOOM",28,3);number(poseLattice.zoom,33,3,1);
        VDP_drawText("B1",1,21);signed_number(poseLattice.basis[0][0],4,21);signed_number(poseLattice.basis[0][1],10,21);
        VDP_drawText("B2",18,21);signed_number((s16)(poseLattice.basis[1][0]+poseLattice.equivalent*poseLattice.basis[0][0]),21,21);
        signed_number((s16)(poseLattice.basis[1][1]+poseLattice.equivalent*poseLattice.basis[0][1]),27,21);
        VDP_drawText("A mode B menu C preset START menu",1,26);
        VDP_drawText(focus==0 ? "D-pad i,j; A: B1,B2,scale,same" : focus<3 ? "D-pad edits x,y; A next mode" : focus==3 ? "Left/Right zoom; A same lattice" : "Right: b2+b1 Left: original A point",1,27);
    } else {
        u16 a=0,b=1;geo_plane(mesh.dim,posePlane,&a,&b);
        VDP_drawText(objectNames[poseKind],1,2);
        VDP_drawText("Plane",1,3);number(a+1,7,3,1);VDP_drawText("-",8,3);number(b+1,9,3,1);
        VDP_drawText("Angle",12,3);number(poseAngle,18,3,3);
        VDP_drawText(running ? "RUN   /256 turns" : "PAUSE /256 turns",23,3);
        number(mesh.vertices,1,21,2);VDP_drawText("vertices",4,21);number(mesh.edges,14,21,3);VDP_drawText("edges ORTHO 10px/unit",18,21);
        VDP_drawText("A pause/run B menu C object START menu",1,26);
        VDP_drawText("Left/Right step; Up/Down plane",1,27);
    }
    VDP_drawText("STACK",1,4);VDP_drawText("/2560",12,4);VDP_drawText("FREE",22,4);
    VDP_drawText("Q",1,22);VDP_drawText("PEAK",7,22);VDP_drawText("BMAX",17,22);
    VDP_drawText("BYTES",1,23);VDP_drawText("FRAMES",17,23);
    VDP_drawText("ACK",1,24);VDP_drawText("GAP",12,24);VDP_drawText("FAIL",24,24);
}
static void start_pose(void)
{
    started=vtimer;gap=0;response=0;lastPoll=vtimer;
    poseKind=kind;poseAngle=angle;posePlane=plane;poseLattice=lattice;
    if(view!=1) { geo_mesh(&mesh,kind);geo_cache(&mesh,&projected,angle,plane,10); }
    work=0;stage=0;done=0;ready=0;requested=0;bytes=0;elapsed=0;peak=0;back=0;failures=0;drainFrames=0;
    geometry_screen();
}
static void enter_geometry(u16 which)
{
    view=which;hasScene=1;ready=1;done=1;requested=1;timingShown=0;timingDone=0;
    if(which==3) { kind=2;angle=0;plane=0;running=0; }
    menu=0;
}
static void geometry_step(void)
{
    u16 i,end;int16_t line[4];uint8_t color;
    if(stage==0) {
        end=(u16)(work+64);for(i=work;i<end;i++) plot_tile(&drawing,i,0);
        work=end;if(work==512) { stage=1;work=0; }return;
    }
    if(stage==2) {
        end=(u16)(work+64);for(i=work;i<end;i++) plot_copy_tile(&surface,&drawing,i);
        work=end;done=(u16)(work==512);return;
    }
    if(view==1) {
        end=(u16)(work+4);if(end>LATTICE_SEGMENTS) end=LATTICE_SEGMENTS;
        for(i=work;i<end;i++) { lattice_segment(&poseLattice,i,line,&color);plot_line(&drawing,line[0],line[1],line[2],line[3],color); }
        work=end;if(work==LATTICE_SEGMENTS) { stage=2;work=0; }
    } else { wireframe_draw(&drawing,&mesh,&projected,work,16);work=(u16)(work+16);if(work>=mesh.edges) { stage=2;work=0; } }
}
static void geometry_input(u16 pressed)
{
    s16 *x,*y;u16 dim=(u16)(kind==0 ? 3 : kind==1 ? 4 : 6),planes=(u16)(dim*(dim-1)/2);
    if(view==1) {
        if(pressed&BUTTON_A) { focus=(u16)((focus+1)%5);geometry_screen(); }
        if(pressed&BUTTON_C) { lattice_init(&lattice,(u16)!lattice.triangular);focus=0;requested=1; }
        if(pressed&BUTTON_DIR) {
            if(focus==4) { if(pressed&BUTTON_RIGHT) lattice_change(&lattice,1);if(pressed&BUTTON_LEFT) lattice_change(&lattice,0); }
            else if(focus==3) {
                if((pressed&BUTTON_RIGHT) && lattice.zoom<3) lattice.zoom++;
                if((pressed&BUTTON_LEFT) && lattice.zoom>1) lattice.zoom--;
            } else {
                x=focus ? &lattice.basis[focus-1][0] : &lattice.i;
                y=focus ? &lattice.basis[focus-1][1] : &lattice.j;
                if((pressed&BUTTON_LEFT) && *x>(focus ? -28 : -8)) *x=(s16)(*x-(focus ? 2 : 1));
                if((pressed&BUTTON_RIGHT) && *x<(focus ? 28 : 8)) *x=(s16)(*x+(focus ? 2 : 1));
                if((pressed&BUTTON_DOWN) && *y>(focus ? -28 : -8)) *y=(s16)(*y-(focus ? 2 : 1));
                if((pressed&BUTTON_UP) && *y<(focus ? 28 : 8)) *y=(s16)(*y+(focus ? 2 : 1));
            }
            requested=1;
        }
    } else {
        if(pressed&BUTTON_A) { running=(u16)!running;geometry_screen(); }
        if(pressed&BUTTON_C) { kind=(u16)((kind+1)%3);plane=0;angle=0;running=0;requested=1; }
        if(pressed&(BUTTON_LEFT|BUTTON_RIGHT)) { angle=(u16)((angle+((pressed&BUTTON_LEFT) ? 240 : 16))&255);running=0;requested=1; }
        if(pressed&BUTTON_UP) { plane=(u16)((plane+1)%planes);requested=1; }
        if(pressed&BUTTON_DOWN) { plane=(u16)((plane+planes-1)%planes);requested=1; }
    }
}
/* Repetition timing deliberately uses only the interrupt-driven VBlank counter.
 * Each phase includes the same per-repetition JOY_update/read polling overhead.
 * No application DMA is pending. No frame waits occur inside a timed phase. */
static void timing_screen(void)
{
    u16 i;menu=0;
    for(i=1;i<=3;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);heading();
    VDP_drawText("6D CPU TIMINGS / VBlank intervals",1,3);
    VDP_drawText("Timer check: two frame waits",1,5);number(timerValidation,32,5,5);
    VDP_drawText("PROJECTION+CACHE x256 VB",1,7);number(bench[0],29,7,8);
    VDP_drawText("CLEAR+RASTER x16 VB",1,9);number(bench[1],29,9,8);
    VDP_drawText("SNAPSHOT+INVALIDATE x256 VB",1,11);number(bench[2],29,11,8);
    VDP_drawText("EMPTY+POLL x256 VB",1,13);number(bench[3],29,13,8);
    VDP_drawText("EMPTY+POLL x16 VB",1,15);number(bench[4],29,15,8);
    VDP_drawText("Last pose upload BYTES",1,17);number(bytes,28,17,8);
    VDP_drawText("Last pose drain VBlanks",1,18);number(drainFrames,28,18,8);
    VDP_drawText("Last pose total VBlanks",1,19);number(elapsed,28,19,8);
    VDP_drawText("STACK",1,20);number(stack_watermark(),7,20,5);VDP_drawText("FREE",20,20);number(MEM_getFree(),26,20,5);
    VDP_drawText("1 VB ~16.7ms NTSC. Poll included.",1,22);
    VDP_drawText("Resolution: 1 VB per batch, no DMA",1,23);
    VDP_drawText(timingCancel ? "CANCELLED, rerun with A" : "DONE: photograph all rows",1,24);
    VDP_drawText("A repeat B menu START paused cube",1,26);
}
static void benchmark(void)
{
    u16 phase,i,reps;u32 t;timingCancel=0;
    for(i=0;i<5;i++) bench[i]=0;
    t=vtimer;SYS_doVBlankProcess();SYS_doVBlankProcess();timerValidation=vtimer-t;
    for(phase=0;phase<5;phase++) {
        reps=(u16)((phase==1 || phase==4) ? 16 : 256);t=vtimer;
        for(i=0;i<reps;i++) {
            if(phase==0) geo_cache(&mesh,&projected,0,0,10);
            else if(phase==1) { plot_clear(&drawing,0);wireframe_draw(&drawing,&mesh,&projected,0,mesh.edges); }
            else if(phase==2) { plot_invalidate(&surface);upload_prepare(&batch,&surface);upload_complete(&batch); }
            JOY_update();if(JOY_readJoypad(JOY_1)&BUTTON_B) { timingCancel=1;break; }
        }
        bench[phase]=vtimer-t;if(timingCancel) break;
    }
    timingDone=1;timingShown=1;
    timing_screen();
}
int main(bool hardReset)
{
    u16 old=0,state,pressed,i,n; u32 now,dt;
    (void)hardReset;
    /* SGDK soft reset can retain C globals. Reset application state explicitly. */
    menu=1;selection=0;done=0;ready=0;cursor=0;uiDirty=1;hasScene=0;
    bytes=0;elapsed=0;peak=0;back=0;gap=0;response=0;failures=0;inputPending=0;
    view=0;rootChoice=0;focus=0;kind=2;angle=0;plane=0;running=0;timingShown=0;timingDone=0;requested=1;
    lattice_init(&lattice,0);poseLattice=lattice;stackPeak=0;mark_stack();
    VDP_setScreenWidth320();VDP_setScreenHeight224();
    JOY_setSupport(PORT_1,JOY_SUPPORT_3BTN);
    if(!portability_ok()) {
        VDP_drawText("BOOT SELF-TEST FAIL",2,8);
        while(TRUE) SYS_doVBlankProcess();
    }
    /* Fail closed if a future SDK configuration moves any required allocation. */
    if(VDP_getBGAAddress()!=0xE000 || VDP_getBGBAddress()!=0xC000 ||
       VDP_getWindowAddress()!=0xD000 || VDP_getHScrollTableAddress()!=0xF000 ||
       VDP_getSpriteListAddress()!=0xF400 || TILE_FONT_INDEX!=1440 || planeWidth!=64 || planeHeight!=32) {
        VDP_drawText("M1 VRAM CONFIG FAIL",2,8); while(TRUE) SYS_doVBlankProcess();
    }
    plot_init(&surface);upload_init(&batch);scene.id=0;scene.step=0;scene.batches=0;
    /* Pixel tiles 16..527, 0x0200..0x41FF. Plane B at cell (4,5). */
    for(i=0;i<512;i++) VDP_setTileMapXY(BG_B,TILE_ATTR_FULL(PAL1,FALSE,FALSE,FALSE,PLOT_BASE+i),(u16)(4+i%32),(u16)(5+i/32));
    root_menu();lastPoll=vtimer;
    while(TRUE) {
        SYS_doVBlankProcess(); DMA_waitCompletion();
        now=vtimer;
        if(!ready) bytes+=(u32)batch.count*32u;
        upload_complete(&batch);
        if(inputPending) { dt=now-inputAt; if(dt>response) response=(u16)(dt>65535 ? 65535 : dt); inputPending=0; }
        dt=now-lastPoll;lastPoll=now;if(dt>gap) gap=(u16)(dt>65535 ? 65535 : dt);
        state=JOY_readJoypad(JOY_1);pressed=state & (u16)~old;old=state;
        if(pressed) { inputAt=now;inputPending=1; }
        if(menu==2) {
            if(pressed&BUTTON_UP) { rootChoice=(u16)((rootChoice+3)%4);root_menu(); }
            if(pressed&(BUTTON_DOWN|BUTTON_C)) { rootChoice=(u16)((rootChoice+1)%4);root_menu(); }
            if(pressed&BUTTON_A) {
                if(rootChoice==2) { if(view) hasScene=0;view=0;show_menu();menu_marker(); }
                else enter_geometry((u16)(rootChoice==0 ? 1 : rootChoice==1 ? 2 : 3));
            } else if((pressed&(BUTTON_B|BUTTON_START)) && hasScene) { if(view==3 && timingShown) timing_screen();else if(view) geometry_screen();else show_plot(); }
        } else if(!menu && view) {
            if(timingShown) {
                if(pressed&BUTTON_B) root_menu();
                else if(pressed&BUTTON_START) { view=2;timingShown=0;running=0;requested=1; }
                else if(pressed&BUTTON_A) { timingShown=0;timingDone=0;requested=1; }
            } else if(pressed&(BUTTON_B|BUTTON_START)) root_menu();
            else geometry_input(pressed);
        } else if(menu==1) {
            if(pressed&BUTTON_UP) { selection=(u16)((selection+SCENE_COUNT-1)%SCENE_COUNT);menu_marker(); }
            if(pressed&(BUTTON_DOWN|BUTTON_C)) { selection=(u16)((selection+1)%SCENE_COUNT);menu_marker(); }
            if(pressed&BUTTON_A) begin_scene(selection);
            else if(pressed&BUTTON_START) root_menu();
            else if(pressed&BUTTON_B) { if(hasScene) { selection=scene.id;show_plot(); } else begin_scene(selection); }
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
        if(!menu && view && !timingShown) {
            if(ready && !requested && view==2 && running && vtimer-settledAt>=8) { angle=(u16)((angle+16)&255);requested=1; }
            if(ready && requested) start_pose();
            if(!done) { geometry_step();if(done) drainStarted=vtimer; }
        }
        if(!menu && !view && !done) done=(u16)scene_step(&scene,&surface);
        if(!menu && !view && done && selection==0 && !cursor) draw_cursor();
        n=plot_pending(&surface); if(n>back) back=n;
        if(!menu && !ready && done && !n) {
            /* Entire initial image, including demo cursor, has reached VRAM. */
            elapsed=vtimer-started;ready=1;uiDirty=1;settledAt=vtimer;
            if(view) drainFrames=vtimer-drainStarted;
        }
        upload_prepare(&batch,&surface);
        if(batch.count>peak) peak=batch.count;
        for(i=0;i<batch.count;i++) {
            if(!DMA_queueDma(DMA_VRAM,&batch.snapshot[i*16],(u16)((PLOT_BASE+batch.ids[i])*32),16,2)) {
                failures++; upload_retry(&batch,&surface,i);break;
            }
        }
        if(!view) scene_queued(&scene,&surface,&batch);
        if(!menu && !timingShown && (uiDirty || pressed || (state&BUTTON_DIR) || !(now&7))) { status();uiDirty=0; }
        if(!menu && view==3 && ready && !batch.count && !timingDone) benchmark();
    }
    return 0;
}
