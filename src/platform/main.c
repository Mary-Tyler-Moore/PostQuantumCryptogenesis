#include "portable/probe.h"
#include "portable/scenes.h"
#include "portable/geometry_draw.h"
#include "portable/inspector.h"
#include "portable/m04_display.h"
#include "portable/keygen.h"
#include "portable/key_geometry.h"
#include "portable/kem.h"
#include "portable/coxeter.h"
#include "portable/m07_fixtures.h"
#include "portable/m05_fixtures.h"
#include "portable/m04_fixtures.h"
#include "portable/polynomial_fixture.h"
#include <genesis.h>
#include "build_id.h"
#define PLOT_BASE 16
static Plot surface;
static Plot drawing; /* M2 renders privately; publish only final differing tiles. */
static Upload batch;
static Scene scene;
static const char *names[SCENE_COUNT]={"CLIPPED LINES","SCATTERED POINTS","DENSE LINES","QUEUE SATURATION","PENDING VIEW SWITCHES"};
static const u16 colors[16]={0x000,0xEE0,0x08E,0xEEE,0x200,0x400,0x620,0x840,0xA60,0xC80,0xEA0,0xEC0,0xAE0,0x6E0,0x2E0,0x0E0};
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
static const char *rootNames[14]={"Lattice","Cube","Display tests","6D timing","Polynomial inspector","Modular lab","Polynomial tests/time","Noise histogram","NTT inspector","M4 tests/timing","ML-KEM-512 key generation","Key geometry","Encapsulate / Decapsulate","Coxeter and lattice labs"};
typedef struct { u16 item,step,scale,edges;ToyLwe lwe;s16 x,y;u16 equivalent; } M8Pose;
static M8Pose m8State,m8Pose;
static u16 m8Select=0,m8Menu=1,m8Focus=0,m8Points=0,m8Edges=0,m8Phase=0;
static void m8_menu(void);
static void m8_screen(void);
static void m8_counts(void);
static void m8_prepare(void);
static void m8_draw(void);
static void m8_input(u16 pressed);
static M04Workspace m4Work;
static NttPolynomial m4Snapshot;
static NoiseHistogram m4Histogram;
static Butterfly m4Butterfly;
static M04Result m4Result;
static u16 m4Eta=2,m4Stage=0,m4Inverse=0,m4Ordinal=0,m4PoseEta=2,m4PoseStage=0,m4PoseInverse=0,m4PoseOrdinal=0,m4Checked=0;
static u32 m4Bench[5],m4Timer;
static volatile u32 m4Sum[2],m4Consumed;
static union { KeygenWorkspace keygen;KeyGeometry geometry;KemWorkspace kem; } m5Shared;
#define m5Work m5Shared.keygen
#define m6Data m5Shared.geometry
#define m7Work m5Shared.kem
static u8 m7Secret[3][32];
static u16 m7Step=0,m7Mode=0,m7Busy=0,m7KeyOK=0,m7EncOK=0,m7DecOK=0,m7Equal=0,m7Modified=0,m7Page=0,m7Stack[3];
static u32 m7Times[3];
static void m7_show(void);
static void m7_input(u16 pressed);
static void m7_end(void);
static KeyView m6State,m6Pose;
static u16 m6UI=0,m6Focus=0,m6Cached=0,m6Need=0,m6Target=0,m6WantInspect=0,m6Erase=0;
static void m6_show(void);
static void m6_begin(void);
static void m6_run(void);
static void m6_input(u16 pressed);
static u16 m6_keys(void);
static u8 m5Ek[800],m5Dk[1632],m5Digest[64];
static u16 m5Fixture=0,m5Checked=0,m5Mode=0,m5Stage=4,m5Component=0,m5Row=0,m5Column=1,m5Index=0,m5EkMatch=0,m5DkMatch=0;
static u32 m5Times[4];
static void m5_screen(void);
static void m5_run(void);
static void m5_input(u16 pressed);
static void m5_end(void);
static PolyVector polyData;
static Polynomial polyResult;
/* M3 arithmetic scratch and M7 ciphertext have disjoint view lifetimes.
 * Keep the generated ciphertext stable throughout all M7 result/export pages. */
static union { struct { PolyWorkspace workspace;u8 encoded[384]; } arithmetic;u8 cipher[768]; } viewScratch;
#define polyWorkspace viewScratch.arithmetic.workspace
#define polyEncoded viewScratch.arithmetic.encoded
#define m7Cipher viewScratch.cipher
static InspectorPose inspector={0,0,0,0,12,5,3,5},inspectorPose;
static u16 polyChecked=0,polyFailure=0;
static u32 polyTicks,polyOverhead,polyTimerCheck;
static volatile u32 polyConsumed;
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
    VDP_drawText(view>=7 ? "Cryptogenesis / Hash sampling NTT" : view>=4 ? "Cryptogenesis / Arithmetic" : view ? "Cryptogenesis / Geometry" : "Cryptogenesis / Plotter",1,0);
    VDP_drawText("BUILD " BUILD_ID,1,1);
}
static void root_menu(void);
static void geometry_screen(void);
static void arithmetic_screen(void);
static void polynomial_results(void);
static void m4_screen(void);
static void m4_prepare(void);
static void m4_input(u16 pressed);
static void m4_results_screen(void);
static void show_menu(void)
{
    u16 i;
    menu=1;
    /* Hide Plane B without invalidating its map or queued source snapshots. */
    for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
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
    for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);
    VDP_drawText("Cryptogenesis",1,0);VDP_drawText("BUILD " BUILD_ID,1,1);
    VDP_drawText("Cryptogenesis laboratory",6,4);
    for(i=(u16)(rootChoice<7 ? 0 : 7);i<(rootChoice<7 ? 7 : 14);i++) { u16 row=(u16)(7+(i%7)*2);VDP_drawText(rootNames[i],6,row);VDP_drawText(i==rootChoice ? ">" : " ",3,row); }
    VDP_drawText(rootChoice<7 ? "Page 1/2: DOWN after last for M4-5" : "Page 2/2: UP before first for M0-3",1,24);
    VDP_drawText("UP/DOWN select A enter B resume",1,22);
}
static void geometry_screen(void)
{
    if(view==13) { m8_screen();return; }
    if(view==11) { m6_show();return; }
    if(view>=7) { m4_screen();return; }
    if(view>=4) { arithmetic_screen();return; }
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
    if(view==13) m8_prepare();
    else if(view==11) { m6Pose=m6State;if(m6Pose.mode==2 || m6Pose.mode==3) key_orbit_cache(&projected,&m6Data,&m6Pose); }
    else if(view>=7) m4_prepare();
    else if(view>=4) inspectorPose=inspector;
    else if(view!=1) { geo_mesh(&mesh,kind);geo_cache(&mesh,&projected,angle,plane,10); }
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
    if(view==13) { m8_draw();return; }
    if(view==11) {
        u16 limit=(u16)(m6Pose.mode==4 ? 256 : 64);end=(u16)(work+4);if(end>limit) end=limit;
        for(i=work;i<end;i++) { if(m6Pose.mode==2 || m6Pose.mode==3) key_orbit_draw(&drawing,&projected,&m6Pose,i);else key_geometry_draw(&drawing,&m6Data,&m6Pose,m5Digest,i); }
        work=end;if(work==limit) { stage=2;work=0; }
    } else if(view>=7) {
        u16 limit=(u16)(view==7 ? 7 : 256);
        end=(u16)(work+(view==7 ? 1 : 8));if(end>limit) end=limit;
        for(i=work;i<end;i++) { if(view==7) noise_draw(&drawing,&m4Histogram,i);else ntt_draw(&drawing,&m4Snapshot,&m4Butterfly,i); }
        work=end;if(work==limit) { stage=2;work=0; }
    } else if(view>=4) {
        end=(u16)(work+8);if(end>256) end=256;
        for(i=work;i<end;i++) {
            if(view==4) inspector_column(&drawing,&polyData.p[0],&inspectorPose,i);
            else lab_draw(&drawing,&inspectorPose,i);
        }
        work=end;if(work==256) { stage=2;work=0; }
    } else if(view==1) {
        end=(u16)(work+4);if(end>LATTICE_SEGMENTS) end=LATTICE_SEGMENTS;
        for(i=work;i<end;i++) { lattice_segment(&poseLattice,i,line,&color);plot_line(&drawing,line[0],line[1],line[2],line[3],color); }
        work=end;if(work==LATTICE_SEGMENTS) { stage=2;work=0; }
    } else { wireframe_draw(&drawing,&mesh,&projected,work,16);work=(u16)(work+16);if(work>=mesh.edges) { stage=2;work=0; } }
}
static void arithmetic_input(u16 pressed);
static void geometry_input(u16 pressed)
{
    if(view>=7) { m4_input(pressed);return; }
    if(view>=4) { arithmetic_input(pressed);return; }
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
    for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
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
static void hex_word(u16 value,char *out,u16 digits)
{
    static const char hex[]="0123456789ABCDEF";u16 i;
    for(i=0;i<digits;i++) out[i]=hex[(value>>((digits-1-i)*4))&15];
    out[digits]=0;
}
static void arithmetic_screen(void)
{
    const InspectorPose *s=&inspectorPose;char h[4],packed[10];u16 i,pair;
    menu=0;uiDirty=1;PAL_setPalette(PAL1,colors,CPU);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);heading();
    if(view==4) {
        u16 v=polyData.p[0].c[s->index];
        VDP_drawText(s->heatmap ? "DEMO-3329-1 / HEATMAP row*16+col" : "DEMO-3329-1 / COEFFICIENT BARS",1,2);
        VDP_drawText("IDX",1,3);number(s->index,5,3,3);
        VDP_drawText("RES",10,3);number(v,14,3,4);
        VDP_drawText("CTR",19,3);signed_number(poly_centered(v),23,3);
        VDP_drawText("HEX",29,3);VDP_drawText("0x",33,3);hex_word(v,h,3);VDP_drawText(h,35,3);
        VDP_drawText(s->heatmap || s->canonical ? "CANON 0..3328" : "CTR +/-1664",1,21);
        VDP_drawText("PACK12",16,21);pair=(u16)((s->index/2)*3);
        for(i=0;i<3;i++) { hex_word(polyEncoded[pair+i],h,2);packed[i*3]=h[0];packed[i*3+1]=h[1];packed[i*3+2]=' '; }
        packed[8]=0;VDP_drawText(packed,24,21);
        VDP_drawText("L/R index U=0 D=255 A scale C view",1,26);
        VDP_drawText("B/START menu; wait READY to inspect",1,27);
    } else {
        static const char *modes[4]={"WRAPAROUND","MULTIPLICATION CIRCLE","POWERS a^e","INVERSES"};
        u16 r=lab_reduce(s->operand,s->modulus);int16_t inverse=lab_inverse(r,s->modulus);
        VDP_drawText(modes[s->mode],1,2);VDP_drawText("m",1,3);number(s->modulus,3,3,2);
        VDP_drawText("a",7,3);signed_number(s->operand,9,3);VDP_drawText("factor",16,3);number(s->factor,23,3,2);
        VDP_drawText("e",28,3);number(s->exponent,30,3,2);
        if(s->mode==1) VDP_drawText("k -> k*factor mod m, k=0..m-1",1,21);
        else if(s->mode==2) { VDP_drawText("a^e mod m =",1,21);number(lab_power(r,s->exponent,s->modulus),15,21,3); }
        else if(s->mode==3) { VDP_drawText("inverse of a mod m:",1,21);if(inverse<0) VDP_drawText("NONE",23,21);else number((u16)inverse,23,21,3); }
        else { VDP_drawText("a mod m =",1,21);number(r,13,21,3); }
        VDP_drawText("L/R a U/D modulus A example C tweak",1,26);
        VDP_drawText("C: factor/exponent or 5/6 at m=12",1,27);
    }
    VDP_drawText("STACK",1,4);VDP_drawText("/2560",12,4);VDP_drawText("FREE",22,4);
    VDP_drawText("Q",1,22);VDP_drawText("PEAK",7,22);VDP_drawText("BMAX",17,22);
    VDP_drawText("BYTES",1,23);VDP_drawText("FRAMES",17,23);
    VDP_drawText("ACK",1,24);VDP_drawText("GAP",12,24);VDP_drawText("FAIL",24,24);
}
static void arithmetic_input(u16 pressed)
{
    if(view==4) {
        if(pressed&BUTTON_LEFT) inspector.index=(u16)((inspector.index+255)&255);
        if(pressed&BUTTON_RIGHT) inspector.index=(u16)((inspector.index+1)&255);
        if(pressed&BUTTON_UP) inspector.index=0;
        if(pressed&BUTTON_DOWN) inspector.index=255;
        if(pressed&BUTTON_A) inspector.canonical=(u16)!inspector.canonical;
        if(pressed&BUTTON_C) inspector.heatmap=(u16)!inspector.heatmap;
    } else {
        if((pressed&BUTTON_LEFT) && inspector.operand>-48) inspector.operand--;
        if((pressed&BUTTON_RIGHT) && inspector.operand<48) inspector.operand++;
        if((pressed&BUTTON_UP) && inspector.modulus<24) inspector.modulus++;
        if((pressed&BUTTON_DOWN) && inspector.modulus>2) inspector.modulus--;
        if(pressed&BUTTON_A) inspector.mode=(u16)((inspector.mode+1)%4);
        if(pressed&BUTTON_C) {
            if(inspector.mode==1) inspector.factor=(u16)((inspector.factor+1)%inspector.modulus);
            else if(inspector.mode==2) inspector.exponent=(u16)((inspector.exponent+1)&15);
            else { inspector.modulus=12;inspector.operand=(s16)(inspector.operand==5 ? 6 : 5); }
        }
        inspector.factor=(u16)(inspector.factor%inspector.modulus);
    }
    if(pressed) requested=1;
}
static void polynomial_results(void)
{
    u16 i;menu=0;
    for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);heading();
    VDP_drawText("M3 POLYNOMIAL CHECKS / DENSE-LCG-1",1,3);
    if(!polyChecked) { VDP_drawText("RUNNING: wait for DONE",1,6);return; }
    VDP_drawText(polyFailure ? "ARITHMETIC: FAIL" : "ARITHMETIC: PASS",1,6);number(polyFailure,30,6,5);
    VDP_drawText((polyFailure&2) ? "DENSE PRODUCT FAIL" : "DENSE PRODUCT 256/256 PASS",1,8);
    VDP_drawText((polyFailure&8) ? "x*x^255 FAIL" : "x*x^255 = -1 PASS",1,9);
    VDP_drawText((polyFailure&4) ? "ByteEncode_12 FAIL" : "ByteEncode_12 PASS",1,10);
    VDP_drawText("First: 00 1D 00  Last: 80 16 68",1,11);
    VDP_drawText("SCHOOLBOOK x4 VB",1,13);number(polyTicks,27,13,9);
    VDP_drawText("EMPTY+POLL x4 VB",1,14);number(polyOverhead,27,14,9);
    VDP_drawText("Timer check two waits VB",1,15);number(polyTimerCheck,30,15,6);
    VDP_drawText("Output sum",1,17);number(polyConsumed,16,17,12);
    VDP_drawText("POLY 512 VEC 1024 WORKSPACE 512",1,19);
    VDP_drawText("STACK",1,20);number(stack_watermark(),7,20,5);VDP_drawText("FREE",20,20);number(MEM_getFree(),26,20,5);
    VDP_drawText("1 VB ~16.7ms NTSC. Poll included.",1,22);
    VDP_drawText("No plot work/DMA in timed interval",1,23);
    VDP_drawText("DONE: photograph all rows",1,24);
    VDP_drawText("A rerun B/START menu",1,26);
}
static void polynomial_checks(void)
{
    u16 i,j;u32 t,sum=0;
    SYS_doVBlankProcess();DMA_waitCompletion();
    polyFailure=poly_self_test(&polyData,&polyResult,&polyWorkspace,polyEncoded);
    for(i=0;i<256;i++) { polyData.p[0].c[i]=m03_a[i];polyData.p[1].c[i]=m03_b[i]; }
    t=vtimer;SYS_doVBlankProcess();SYS_doVBlankProcess();polyTimerCheck=vtimer-t;
    t=vtimer;for(j=0;j<4;j++) { JOY_update();(void)JOY_readJoypad(JOY_1); }polyOverhead=vtimer-t;
    t=vtimer;
    for(j=0;j<4;j++) { poly_multiply(&polyResult,&polyData.p[0],&polyData.p[1],&polyWorkspace);JOY_update();(void)JOY_readJoypad(JOY_1); }
    polyTicks=vtimer-t;
    for(i=0;i<256;i++) { sum+=polyResult.c[i];if(polyResult.c[i]!=m03_product[i]) polyFailure|=2; }
    polyConsumed=sum;polyChecked=1;
    poly_demo(&polyData.p[0]);poly_encode12(polyEncoded,&polyData.p[0]);
    polynomial_results();lastPoll=vtimer;
}

static void m4_screen(void)
{
    menu=0;uiDirty=1;PAL_setPalette(PAL1,colors,CPU);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);heading();
    if(view==7) {
        VDP_drawText("NOISE-00-1F nonce0 eta",1,2);number(m4PoseEta,23,2,1);VDP_drawText("N=256",27,2);
        VDP_drawText("MEAN/1000",1,3);signed_number(m4Histogram.mean1000,12,3);
        VDP_drawText("VAR/1000",21,3);number(m4Histogram.variance1000,31,3,5);
        VDP_drawText("OBS cyan THEORY amber scale 0..128",1,21);
        VDP_drawText("C eta A resample B/START menu",1,26);
        VDP_drawText("Bins left to right: -3 -2 -1 0 1 2 3",1,27);
    } else {
        VDP_drawText(m4PoseInverse ? "INV DEMO-3329-1 STAGE" : "FWD DEMO-3329-1 STAGE",1,2);
        number(m4PoseStage+1,23,2,1);VDP_drawText("/7 BFLY",24,2);number(m4PoseOrdinal,32,2,3);
        VDP_drawText("i",1,3);number(m4Butterfly.first,3,3,3);
        VDP_drawText("j",8,3);number(m4Butterfly.second,10,3,3);
        VDP_drawText("z",15,3);number(m4Butterfly.twiddle,17,3,4);VDP_drawText("CANON 0..3328",24,3);
        VDP_drawText("IN",1,21);number(m4Butterfly.in0,4,21,4);number(m4Butterfly.in1,10,21,4);
        VDP_drawText("OUT",16,21);number(m4Butterfly.out0,20,21,4);number(m4Butterfly.out1,26,21,4);
        VDP_drawText("L/R stage U/D butterfly C FWD/INV",1,26);
        VDP_drawText(m4PoseInverse && m4PoseStage==6 ? "A first B/START menu; includes /128" : "A first B/START menu; no Montgomery",1,27);
    }
    VDP_drawText("STACK",1,4);VDP_drawText("/2560",12,4);VDP_drawText("FREE",22,4);
    VDP_drawText("Q",1,22);VDP_drawText("PEAK",7,22);VDP_drawText("BMAX",17,22);
    VDP_drawText("BYTES",1,23);VDP_drawText("FRAMES",17,23);
    VDP_drawText("ACK",1,24);VDP_drawText("GAP",12,24);VDP_drawText("FAIL",24,24);
}
static void m4_prepare(void)
{
    u16 i;u8 seed[32];m4PoseEta=m4Eta;m4PoseStage=m4Stage;m4PoseInverse=m4Inverse;m4PoseOrdinal=m4Ordinal;
    if(view==7) {
        for(i=0;i<32;i++) seed[i]=(u8)i;
        sample_noise(&polyData.p[0],seed,0,m4PoseEta,&m4Work.sponge);noise_histogram(&m4Histogram,&polyData.p[0],m4PoseEta);
    } else {
        poly_demo(&polyData.p[0]);for(i=0;i<256;i++) m4Snapshot.c[i]=m4PoseInverse ? m04_forward_demo[i] : polyData.p[0].c[i];
        for(i=0;i<m4PoseStage;i++) ntt_stage(&m4Snapshot,i,m4PoseInverse);
        ntt_inspect(&m4Snapshot,m4PoseStage,m4PoseInverse,m4PoseOrdinal,&m4Butterfly);
    }
}
static void m4_input(u16 pressed)
{
    if(view==7) { if(pressed&BUTTON_C) m4Eta=(u16)(5-m4Eta); }
    else {
        if((pressed&BUTTON_RIGHT) && m4Stage<6) m4Stage++;
        if((pressed&BUTTON_LEFT) && m4Stage>0) m4Stage--;
        if(pressed&BUTTON_UP) m4Ordinal=(u16)((m4Ordinal+1)&127);
        if(pressed&BUTTON_DOWN) m4Ordinal=(u16)((m4Ordinal+127)&127);
        if(pressed&BUTTON_C) { m4Inverse=(u16)!m4Inverse;m4Stage=0;m4Ordinal=0; }
        if(pressed&BUTTON_A) { m4Stage=0;m4Ordinal=0; }
    }
    if(pressed) requested=1;
}
static void m4_results_screen(void)
{
    static const char *primitive[10]={"PASS","SHA3-256","SHA3-512","SHAKE128","SHAKE256","MATRIX","CBD","FORWARD NTT","INVERSE NTT","NTT PRODUCT"};
    u16 i;menu=0;for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);heading();VDP_drawText("M4 PRIMITIVES / DENSE-LCG-1",1,3);
    if(!m4Checked) { VDP_drawText("RUNNING: wait for DONE",1,6);return; }
    VDP_drawText("SUITE",1,5);VDP_drawText(primitive[m4Result.primitive],8,5);VDP_drawText("fixture",23,5);number(m4Result.fixture,32,5,4);
    VDP_drawText("Full comparisons",1,6);number(m4Result.comparisons,21,6,3);
    VDP_drawText("HASH SAMPLERS NTT PRODUCT",1,7);VDP_drawText(m4Result.primitive ? "FAIL" : "PASS",29,7);
    VDP_drawText("SCHOOLBOOK x4 VB",1,9);number(m4Bench[0],27,9,9);
    VDP_drawText("FULL NTT PATH x4 VB",1,10);number(m4Bench[1],27,10,9);
    VDP_drawText("SHAKE 64-bit x4 VB",1,12);number(m4Bench[2],27,12,9);
    VDP_drawText("SHAKE pair32 x4 VB",1,13);number(m4Bench[3],27,13,9);
    VDP_drawText("EMPTY+POLL x4 VB",1,15);number(m4Bench[4],27,15,9);
    VDP_drawText("Timer check two waits VB",1,16);number(m4Timer,30,16,6);
    VDP_drawText("Output sums school / NTT",1,18);number(m4Sum[0],1,19,9);number(m4Sum[1],15,19,9);
    VDP_drawText("STACK",1,20);number(stack_watermark(),7,20,5);VDP_drawText("FREE",20,20);number(MEM_getFree(),26,20,5);
    VDP_drawText("Selected pair32; 1VB ~16.7ms NTSC",1,22);
    VDP_drawText("NTT includes 2 FWD, pairs, INV",1,23);
    VDP_drawText("DONE: photograph all rows",1,24);VDP_drawText("A rerun B/START menu; no timed DMA",1,26);
}
static void m4_checks(void)
{
    u16 phase,i,j;u32 t;u8 seed[32];
    SYS_doVBlankProcess();DMA_waitCompletion();m04_suite(&m4Result,&m4Work,&polyData,&polyResult);
    for(i=0;i<32;i++) seed[i]=(u8)i;
    for(i=0;i<256;i++) { polyData.p[0].c[i]=m03_a[i];polyData.p[1].c[i]=m03_b[i]; }
    t=vtimer;SYS_doVBlankProcess();SYS_doVBlankProcess();m4Timer=vtimer-t;
    for(phase=0;phase<5;phase++) {
        t=vtimer;
        for(j=0;j<4;j++) {
            if(phase==0) poly_multiply(&polyResult,&polyData.p[0],&polyData.p[1],&polyWorkspace);
            else if(phase==1) ntt_product(&polyResult,&polyData.p[0],&polyData.p[1],&m4Work.ntt);
            else if(phase<4) sponge_hash(&m4Work.sponge,3,(u16)(phase-2),m4Work.bytes,400,seed,32);
            JOY_update();(void)JOY_readJoypad(JOY_1);
        }
        m4Bench[phase]=vtimer-t;
        if(phase<2) {
            u32 sum=0;for(i=0;i<256;i++) { sum+=polyResult.c[i];if(polyResult.c[i]!=m03_product[i]) { m4Result.primitive=9;m4Result.fixture=phase; } }m4Sum[phase]=sum;
        } else if(phase<4) m4Consumed=m4Work.bytes[0]+m4Work.bytes[399];
    }
    m4Checked=1;m4_results_screen();lastPoll=vtimer;
}
/* Deterministic public lab session. One replayed snapshot; no secret history. */
static void m5_end(void)
{
    lab_clear(&m5Shared,sizeof(m5Shared));lab_clear(m5Ek,sizeof(m5Ek));lab_clear(m5Dk,sizeof(m5Dk));
    lab_clear(m5Digest,sizeof(m5Digest));lab_clear(&m4Snapshot,sizeof(m4Snapshot));m5Checked=0;
}
static void m5_hex(const u8 *p,u16 x,u16 y)
{
    static const char digits[]="0123456789ABCDEF";char text[17];u16 i;
    for(i=0;i<8;i++) { text[2*i]=digits[p[i]>>4];text[2*i+1]=digits[p[i]&15]; }
    text[16]=0;VDP_drawText(text,x,y);
}
static void m5_screen(void)
{
    static const char *stages[8]={"s SMALL SIGNED COEFFICIENT","s_hat SECRET NTT CANONICAL","e SMALL SIGNED COEFFICIENT","e_hat ERROR NTT CANONICAL","A_hat MATRIX NTT CANONICAL","ROW PRODUCT BEFORE ERROR NTT","SUM PLUS e_hat NTT CANONICAL","t_hat PUBLIC VECTOR NTT"};
    u16 i;u32 t=vtimer;menu=0;
    for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);
    VDP_drawText("Cryptogenesis / ML-KEM-512",1,0);VDP_drawText("BUILD " BUILD_ID,1,1);
    VDP_drawText("DETERMINISTIC LAB / DISPOSABLE",1,3);VDP_drawText(m05_fixtures[m5Fixture].id,1,4);
    if(!m5Checked) { VDP_drawText("GENERATING: please wait",1,7);return; }
    if(!m5Mode) {
        VDP_drawText("ek",1,6);number(m5EkMatch,5,6,3);VDP_drawText("/800",8,6);VDP_drawText(m5EkMatch==800 ? "PASS" : "FAIL",16,6);
        VDP_drawText("dk",1,7);number(m5DkMatch,5,7,4);VDP_drawText("/1632",9,7);VDP_drawText(m5DkMatch==1632 ? "PASS" : "FAIL",16,7);
        VDP_drawText("Full bytes compared, not digests",1,9);
        VDP_drawText("SHA3-256 prefixes / 64 bits",1,11);
        VDP_drawText("ek",1,12);m5_hex(m5Digest,5,12);
        VDP_drawText("dk",1,13);m5_hex(m5Digest+32,5,13);
        VDP_drawText("KEYGEN VB",1,15);number(m5Times[0],24,15,8);
        VDP_drawText("COMPARE VB",1,16);number(m5Times[1],24,16,8);
        VDP_drawText("DISPLAY HASHES VB",1,17);number(m5Times[2],24,17,8);
        VDP_drawText("DRAW VB",1,18);
        VDP_drawText("STACK",1,20);number(stack_watermark(),7,20,4);VDP_drawText("/2560 FREE",12,20);number(MEM_getFree(),24,20,5);
        VDP_drawText("DONE: photograph results",1,22);
        VDP_drawText("A inspect C next fixture DOWN geometry",1,25);VDP_drawText("B/START end session and clear",1,26);
        m5Times[3]=vtimer-t;number(m5Times[3],24,18,8);
    } else {
        VDP_drawText(stages[m5Stage],1,6);
        VDP_drawText("STAGE",1,8);number(m5Stage,7,8,1);VDP_drawText("COMP",12,8);number(m5Component,17,8,1);
        VDP_drawText("ROW",1,10);number(m5Row,5,10,1);VDP_drawText("COLUMN",10,10);number(m5Column,17,10,1);
        VDP_drawText("COEFFICIENT INDEX",1,12);number(m5Index,21,12,3);
        VDP_drawText("VALUE",1,14);
        if(m5Stage==0 || m5Stage==2) signed_number(poly_centered(m4Snapshot.c[m5Index]),9,14);
        else number(m4Snapshot.c[m5Index],9,14,4);
        VDP_drawText(m5Stage==0 || m5Stage==2 ? "SIGNED -3..3 coefficient domain" : "NTT DOMAIN / residues 0..3328",1,16);
        VDP_drawText("Snapshot replay; keys unchanged",1,19);
        VDP_drawText("L/R index U/D index +/-16",1,23);
        VDP_drawText("A next stage C component/matrix",1,25);VDP_drawText("B results START end and clear",1,26);
    }
}
static void m5_replay(void)
{
    m6Cached=0;
    VDP_drawText("REPLAYING FIXTURE...",1,21);SYS_doVBlankProcess();DMA_waitCompletion();
    keygen_snapshot(&m4Snapshot,m5Stage,m5Component,m5Row,m5Column,m05_fixtures[m5Fixture].d,&m5Work);
    m5_screen();lastPoll=vtimer;
}
static void m5_run(void)
{
    u32 t;const KeygenFixture *f=&m05_fixtures[m5Fixture];
    SYS_doVBlankProcess();DMA_waitCompletion();t=vtimer;
    lab_keygen(m5Ek,m5Dk,f->d,f->z,&m5Work);m5Times[0]=vtimer-t;
    t=vtimer;m5EkMatch=lab_compare(m5Ek,f->ek,800);m5DkMatch=lab_compare(m5Dk,f->dk,1632);m5Times[1]=vtimer-t;
    t=vtimer;sponge_hash(&m4Work.sponge,0,SPONGE_BACKEND,m5Digest,32,m5Ek,800);
    sponge_hash(&m4Work.sponge,0,SPONGE_BACKEND,m5Digest+32,32,m5Dk,1632);m5Times[2]=vtimer-t;
    lab_clear(&m4Work,sizeof(m4Work));m5Checked=1;m5_screen();lastPoll=vtimer;
}
static void m5_input(u16 pressed)
{
    if(pressed&BUTTON_START) { m5_end();root_menu();return; }
    if(!m5Mode) {
        if(pressed&BUTTON_DOWN) { m6_begin();return; }
        if(pressed&BUTTON_B) { m5_end();root_menu(); }
        else if(pressed&BUTTON_C) { m5_end();m5Fixture=(u16)((m5Fixture+1)%3);m5_screen(); }
        else if(pressed&BUTTON_A) { m5Mode=1;m5Stage=4;m5Row=0;m5Column=1;m5Index=0;m5Component=0;m5_replay(); }
    } else {
        if(pressed&BUTTON_B) { lab_clear(&m4Snapshot,sizeof(m4Snapshot));m5Mode=0;m5_screen();return; }
        if(pressed&BUTTON_A) m5Stage=(u16)((m5Stage+1)%8);
        if(pressed&BUTTON_C) { m5Component=(u16)!m5Component;m5Row=m5Component;m5Column=(u16)!m5Row; }
        if(pressed&BUTTON_LEFT) m5Index=(u16)((m5Index+255)&255);
        if(pressed&BUTTON_RIGHT) m5Index=(u16)((m5Index+1)&255);
        if(pressed&BUTTON_UP) m5Index=(u16)((m5Index+16)&255);
        if(pressed&BUTTON_DOWN) m5Index=(u16)((m5Index+240)&255);
        if(pressed) m5_replay();
    }
}

static u16 m6_keys(void)
{
    const KeygenFixture *f=&m05_fixtures[m5Fixture];
    m5EkMatch=lab_compare(m5Ek,f->ek,800);m5DkMatch=lab_compare(m5Dk,f->dk,1632);
    return (u16)(m5EkMatch==800 && m5DkMatch==1632);
}
static void m6_begin(void)
{
    view=11;hasScene=1;menu=0;m6UI=0;timingShown=0;m6WantInspect=0;
    key_view_default(&m6State);m6Pose=m6State;m6Target=m5Fixture;
    if(!m6Cached) m6Need=1;
    ready=1;done=1;requested=1;m6_show();
}
static void m6_header(void)
{
    VDP_drawText("Cryptogenesis / Key geometry",1,0);VDP_drawText("BUILD " BUILD_ID,1,1);
    VDP_drawText(m05_fixtures[m5Fixture].id,1,2);
}
static void m6_show(void)
{
    static const char *modes[6]={"GROUP8 OVERLAY","GROUP8 SIDE BY SIDE","ORBIT 256D","ORBIT 512D","RAD1 COEFF ENCODING","FP1 KEY ENCODING"};
    u16 i;menu=0;uiDirty=1;
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);m6_header();
    if(m6Need) { for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);VDP_drawText("Generating fixture: please wait",1,6);return; }
    if(m6UI==2) {
        u16 point=m6State.point,comp=(u16)(point/32),start=(u16)((point%32)*8);
        for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
        VDP_drawText("DISPOSABLE LAB / COEFF CENTERED",1,4);
        VDP_drawText("LAYER",1,5);number(m6State.layer+1,7,5,1);VDP_drawText("POINT",12,5);number(point,18,5,2);
        for(i=0;i<8;i++) {
            VDP_drawText("COMP",1,(u16)(7+i));number(comp,6,(u16)(7+i),1);
            VDP_drawText("INDEX",10,(u16)(7+i));number(start+i,16,(u16)(7+i),3);
            VDP_drawText("VALUE",22,(u16)(7+i));signed_number(key_source(&m6Data,m6State.layer,comp,(u16)(start+i)),28,(u16)(7+i));
        }
        VDP_drawText(m6State.layer==2 ? "t: decoded ek, inverse NTT copy" : "s/e: CBD eta3 coefficient samples",1,17);
        VDP_drawText("1 s secret 2 e error 3 t public",1,19);
        VDP_drawText(m6_keys() ? "KEYS 800/800 1632/1632 PASS" : "KEYS FAIL",1,21);
        VDP_drawText("C layer L/R point B return to plot",1,25);VDP_drawText("START settings; same camera retained",1,26);return;
    }
    if(m6UI==1) {
        static const char *fields[7]={"View","Units/pixel zoom","Per-layer normalization","Independent rotation","Angle of selected layer","Component (256D/radial)","Fixture"};
        for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
        VDP_drawText("SETTINGS / deterministic lab",1,4);
        for(i=0;i<7;i++) { VDP_drawText(i==m6Focus ? ">" : " ",1,(u16)(6+i*2));VDP_drawText(fields[i],3,(u16)(6+i*2)); }
        number(m6State.mode,34,6,1);number(128u>>m6State.zoom,34,8,3);number(m6State.normalize,34,10,1);
        number(m6State.independent,34,12,1);number(m6State.angle[m6State.independent ? m6State.layer : 0],34,14,3);number(m6State.component,34,16,1);number(m6Target,34,18,1);
        VDP_drawText("ABS+shared preserves magnitude",1,20);VDP_drawText("NORMAL/independent: exploration only",1,21);
        VDP_drawText("U/D field L/R or A change B plot",1,24);VDP_drawText("C reset shared camera/scale START plot",1,26);return;
    }
    PAL_setPalette(PAL1,colors,CPU);PAL_setColor(20,0xE0E);
    VDP_drawText(modes[m6Pose.mode],15,2);
    VDP_drawText("L",1,3);number(m6Pose.layer+1,3,3,1);VDP_drawText(m6Pose.mode==2 || m6Pose.mode==3 ? "SH" : "PT",6,3);number((m6Pose.mode==2 || m6Pose.mode==3) ? (m6Pose.point&31u)*16 : m6Pose.point,9,3,3);
    VDP_drawText("ROT",14,3);number(m6Pose.angle[m6Pose.independent ? m6Pose.layer : 0],18,3,3);
    VDP_drawText("U/P",23,3);number(128u>>m6Pose.zoom,27,3,3);
    VDP_drawText("STACK",1,4);VDP_drawText("/2560",12,4);VDP_drawText("FREE",22,4);
    VDP_drawText("1 s + cyan 2 e x magenta 3 t [] amber",1,21);
    VDP_drawText("Q",1,22);VDP_drawText("PEAK",7,22);VDP_drawText("BMAX",17,22);
    VDP_drawText("BYTES",1,23);VDP_drawText("FRAMES",17,23);
    VDP_drawText("ACK",1,24);VDP_drawText("GAP",12,24);VDP_drawText("FAIL",24,24);
    if(m6Pose.mode==4) VDP_drawText("RAD1: signed radius; index-angle spokes",1,26);
    else if(m6Pose.mode==5) { VDP_drawText("FP1 SHA3 ek/8B",1,26);m5_hex(m5Digest,19,26); }
    else VDP_drawText(m6Pose.normalize ? "NORMAL: s/e 1/16 t32 units/pixel" : m6Pose.mode>=2 ? "HV-SP1 ABS orbit0..496 step16" : "G8-SP1 ABS / coeff centered",1,26);
    if(m6Pose.independent && m6Pose.mode<4) VDP_drawText("INDEP",32,26);
    VDP_drawText(m6Pose.mode<2 ? "L/R +/-1 U/D +/-32 A src START opts" : "L/R sample C layer START options",1,27);
}
static void m6_run(void)
{
    if(m6Cached) { (void)m6_keys();lab_clear(&drawing,sizeof(drawing));lab_clear(&projected,sizeof(projected));plot_init(&surface);lab_clear(&batch,sizeof(batch));upload_init(&batch); }
    if(!m5Checked || m5Fixture!=m6Target) { m5_end();m5Fixture=m6Target;m5Mode=0;m5_run(); }
    VDP_drawText("Deriving coefficient cache...",1,24);SYS_doVBlankProcess();DMA_waitCompletion();
    key_geometry_derive(&m6Data,m05_fixtures[m5Fixture].d,m5Ek,&m4Work.sponge,&m4Snapshot,polyEncoded);
    m6Cached=1;m6Need=0;(void)m6_keys();ready=1;done=1;requested=1;lastPoll=vtimer;m6_show();
}
static void m6_input(u16 pressed)
{
    if(m6UI==2) {
        if(pressed&BUTTON_B) { (void)m6_keys();m6UI=0;timingShown=0;requested=1;ready=1;done=1;return; }
        if(pressed&BUTTON_START) { m6UI=1;timingShown=1;m6_show();return; }
        if(pressed&BUTTON_C) m6State.layer=(u16)((m6State.layer+1)%3);
        if(pressed&BUTTON_RIGHT) m6State.point=(u16)((m6State.point+1)%64);
        if(pressed&BUTTON_LEFT) m6State.point=(u16)((m6State.point+63)%64);
        if(pressed) m6_show();return;
    }
    if(m6UI==1) {
        if(pressed&(BUTTON_B|BUTTON_START)) { m6UI=0;timingShown=0;requested=1;m6_show();return; }
        if(pressed&BUTTON_UP) m6Focus=(u16)((m6Focus+6)%7);
        if(pressed&BUTTON_DOWN) m6Focus=(u16)((m6Focus+1)%7);
        if(pressed&BUTTON_C) { u16 mode=m6State.mode,point=m6State.point,layer=m6State.layer;key_view_default(&m6State);m6State.mode=mode;m6State.point=point;m6State.layer=layer;requested=1; }
        if(pressed&(BUTTON_LEFT|BUTTON_RIGHT|BUTTON_A)) {
            u16 back=(u16)((pressed&BUTTON_LEFT)!=0),i;
            if(m6Focus==0) m6State.mode=(u16)((m6State.mode+(back ? 5 : 1))%6);
            else if(m6Focus==1) m6State.zoom=(u16)((m6State.zoom+(back ? 4 : 1))%5);
            else if(m6Focus==2) m6State.normalize=(u16)!m6State.normalize;
            else if(m6Focus==3) { m6State.independent=(u16)!m6State.independent;if(!m6State.independent) for(i=1;i<3;i++) m6State.angle[i]=m6State.angle[0]; }
            else if(m6Focus==4) { i=(u16)(m6State.independent ? m6State.layer : 0);m6State.angle[i]=(u16)((m6State.angle[i]+(back ? 240 : 16))&255); }
            else if(m6Focus==5) m6State.component=(u16)!m6State.component;
            else { m6Target=(u16)((m6Target+(back ? 2 : 1))%3);m6Need=1; }
            requested=1;
        }
        if(pressed) m6_show();return;
    }
    if(pressed&BUTTON_B) { (void)m6_keys();m5_end();m6Cached=0;m6Need=0;m6Erase=1;root_menu();return; }
    if(pressed&BUTTON_START) { m6UI=1;timingShown=1;m6_show();return; }
    if(pressed&BUTTON_C) m6State.layer=(u16)((m6State.layer+1)%3);
    if(pressed&BUTTON_RIGHT) m6State.point=(u16)((m6State.point+1)%64);
    if(pressed&BUTTON_LEFT) m6State.point=(u16)((m6State.point+63)%64);
    if(pressed&BUTTON_UP) m6State.point=(u16)((m6State.point+32)%64);
    if(pressed&BUTTON_DOWN) m6State.point=(u16)((m6State.point+32)%64);
    if(pressed&BUTTON_A) { if(m6State.mode<2) m6WantInspect=1;else { m6UI=1;timingShown=1;m6_show();return; } }
    if(pressed&(BUTTON_DIR|BUTTON_C)) requested=1;
}

static void m7_fingerprint(const u8 *hash,u16 x,u16 y)
{
    u16 i,j;char row[17];m5_hex(hash,x,y);
    for(i=0;i<4;i++) { for(j=0;j<16;j++) { u16 bit=(u16)(i*16+j);row[j]=(hash[bit/8]&(0x80u>>(bit%8))) ? '#' : '.'; }row[16]=0;VDP_drawText(row,x,(u16)(y+1+i)); }
}
static void m7_end(void)
{
    m5_end();m6Cached=0;lab_clear(m7Cipher,sizeof(m7Cipher));lab_clear(m7Secret,sizeof(m7Secret));m7Step=0;m7Mode=0;m7KeyOK=0;m7EncOK=0;m7DecOK=0;m7Equal=0;m7Modified=0;
    { u16 i;for(i=0;i<3;i++) { m7Times[i]=0;m7Stack[i]=0; } }
}
static void m7_show(void)
{
    u16 i;menu=0;for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);VDP_drawText("Cryptogenesis / ML-KEM-512",1,0);VDP_drawText("BUILD " BUILD_ID,1,1);
    VDP_drawText("DETERMINISTIC DISPOSABLE LAB",1,3);VDP_drawText("KEM-ACVP-1-1",1,4);
    if(m7Busy) { VDP_drawText("COMPUTING: please wait",1,7);return; }
    if(m7Mode==2) {
        char row[33];static const char hex[]="0123456789ABCDEF";u16 j,k;
        VDP_drawText("GENERATED CIPHERTEXT HEX PAGE",1,6);number(m7Page,32,6,1);VDP_drawText("/5",33,6);
        for(i=0;i<8;i++) { for(j=0;j<16;j++) { k=(u16)(m7Page*128+i*16+j);row[2*j]=hex[m7Cipher[k]>>4];row[2*j+1]=hex[m7Cipher[k]&15]; }row[32]=0;VDP_drawText(row,3,(u16)(9+i)); }
        VDP_drawText("L/R page B return START end",1,25);return;
    }
    if(m7Mode==1) {
        VDP_drawText("MODIFIED FIXTURE / BYTE17 XOR80",1,7);
        VDP_drawText("RETURNED SECRET / KNOWN ANSWER",1,10);
        VDP_drawText(m7Modified ? "32/32 PASS" : "FAIL",10,12);
        VDP_drawText("Independent full32-byte expectation",1,15);
        VDP_drawText("This is a fixture self-test",1,17);
        VDP_drawText("Photograph; B valid results",1,24);VDP_drawText("START end and clear",1,26);return;
    }
    VDP_drawText("1 GENERATE",1,6);VDP_drawText(m7Step>=1 ? (m7KeyOK ? "KEYS PASS" : "FAIL") : "WAIT",22,6);
    VDP_drawText("2 ENCAPSULATE",1,7);VDP_drawText(m7Step>=2 ? (m7EncOK ? "C768 K32 PASS" : "FAIL") : "WAIT",22,7);
    VDP_drawText("3 HOST-CIPHER DECAP",1,8);VDP_drawText(m7Step>=3 ? (m7DecOK ? "K32 PASS" : "FAIL") : "WAIT",22,8);
    VDP_drawText("4 FULL32 COMPARE",1,9);VDP_drawText(m7Step>=4 ? (m7Equal ? "32/32 MATCH" : "FAIL") : "WAIT",22,9);
    VDP_drawText("RAW VB: KEYGEN / ENCAP / DECAP",1,11);
    for(i=0;i<3;i++) { number(m7Times[i],(u16)(1+i*12),12,8);number(m7Stack[i],(u16)(1+i*12),14,5); }
    VDP_drawText("STACK HIGH-WATER /2560",1,13);
    VDP_drawText("ENC SHA3-256/8B",1,16);VDP_drawText("DEC SHA3-256/8B",21,16);
    if(m7Step>=4 && m7Equal) { m7_fingerprint(m5Digest,1,17);m7_fingerprint(m5Digest+32,21,17); }
    VDP_drawText("WS gen3626 enc/dec4458 FREE",1,23);number(MEM_getFree(),30,23,5);
    VDP_drawText(m7Step>=4 ? "DONE: photograph stage results" : "A executes the next stage",1,24);
    VDP_drawText("C modified test RIGHT ciphertext",1,25);VDP_drawText("B/START end session and clear",1,26);
}
static void m7_execute(u16 modified)
{
    u32 t;int status;
    m7Busy=1;m7_show();SYS_doVBlankProcess();DMA_waitCompletion();
    if(modified) {
        /* Test harness mutates a known public fixture, not an API validity flag. */
        m7Cipher[17]^=0x80;
        status=kem_decaps(m7Secret[2],32,m5Dk,1632,m7Cipher,768,&m7Work);
        m7Modified=(u16)(status==0 && lab_compare(m7Secret[2],m07_modified_k,32)==32);
        /* Restore actual generated ciphertext deterministically (verified full
         * bytes before mutation); export remains the actual generated buffer. */
        m7Cipher[17]^=0x80;m7Mode=1;
    } else if(m7Step==0) {
        m5_end();m6Cached=0;m5Fixture=0;t=vtimer;
        lab_keygen(m5Ek,m5Dk,m05_fixtures[0].d,m05_fixtures[0].z,&m5Work);m7Times[0]=vtimer-t;
        m7KeyOK=(u16)(lab_compare(m5Ek,m05_fixtures[0].ek,800)==800 && lab_compare(m5Dk,m05_fixtures[0].dk,1632)==1632);m7Step=1;
    } else if(m7Step==1) {
        t=vtimer;status=kem_encaps(m7Cipher,768,m7Secret[0],32,m5Ek,800,m07_m,32,&m7Work);m7Times[1]=vtimer-t;
        m7EncOK=(u16)(status==0 && lab_compare(m7Cipher,m07_c,768)==768 && lab_compare(m7Secret[0],m07_k,32)==32);m7Step=2;
    } else if(m7Step==2) {
        t=vtimer;status=kem_decaps(m7Secret[1],32,m5Dk,1632,m07_c,768,&m7Work);m7Times[2]=vtimer-t;
        m7DecOK=(u16)(status==0 && lab_compare(m7Secret[1],m07_k,32)==32);m7Step=3;
    } else {
        m7Equal=(u16)(lab_compare(m7Secret[0],m7Secret[1],32)==32 && m7EncOK && m7DecOK);
        if(m7Equal) { sponge_hash(&m4Work.sponge,0,SPONGE_BACKEND,m5Digest,32,m7Secret[0],32);sponge_hash(&m4Work.sponge,0,SPONGE_BACKEND,m5Digest+32,32,m7Secret[1],32);lab_clear(&m4Work,sizeof(m4Work)); }
        m7Step=4;
    }
    if(!modified && m7Step<=3) m7Stack[m7Step-1]=stack_watermark();
    m7Busy=0;m7_show();lastPoll=vtimer;
}
static void m7_input(u16 pressed)
{
    if(pressed&BUTTON_START) { m7_end();root_menu();return; }
    if(m7Mode==1) { if(pressed&BUTTON_B) { m7Mode=0;m7_show(); }return; }
    if(m7Mode==2) {
        if(pressed&BUTTON_LEFT) m7Page=(u16)((m7Page+5)%6);
        if(pressed&BUTTON_RIGHT) m7Page=(u16)((m7Page+1)%6);
        if(pressed&BUTTON_B) m7Mode=0;
        if(pressed) m7_show();return;
    }
    if(pressed&BUTTON_B) { m7_end();root_menu(); }
    else if(pressed&BUTTON_A) m7_execute(0);
    else if((pressed&BUTTON_C) && m7Step>=4) m7_execute(1);
    else if((pressed&BUTTON_RIGHT) && m7Step>=2) { m7Mode=2;m7Page=0;m7_show(); }
}

static const char *m8Names[8]={"B6 CUBE / FIG6","B6 STRIP / FIG7","B6 SIGNED ROOTS","E6 ROOTS / FIG2d","F4 ROOTS / CP12","E8 ROOTS / CP30","SCALAR LWE","NEAREST LATTICE POINT"};
static u16 m8_object(u16 item) { return (u16)(item<2 ? 0 : item-1); }
static void m8_defaults(void)
{
    m8State.item=m8Select;m8State.step=0;m8State.scale=(u16)(m8Select==0 ? 48 : m8Select==1 ? 24 : 32);m8State.edges=1;
    m8State.lwe.a=5;m8State.lwe.s=3;m8State.lwe.e=1;m8State.lwe.q=17;m8State.x=27;m8State.y=14;m8State.equivalent=0;m8Focus=0;
}
static void m8_menu(void)
{
    u16 i;m8Menu=1;menu=0;timingShown=1;
    for(i=1;i<16;i++) PAL_setColor((u16)(16+i),0);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);VDP_drawText("Cryptogenesis / Coxeter and lattices",1,0);VDP_drawText("BUILD " BUILD_ID,1,1);
    for(i=0;i<8;i++) { VDP_drawText(m8Names[i],5,(u16)(5+2*i));VDP_drawText(i==m8Select ? ">" : " ",2,(u16)(5+2*i)); }
    VDP_drawText("UP/DOWN select A enter B root",1,24);VDP_drawText("Reference geometry, not ML-KEM",1,26);
}
static void m8_screen(void)
{
    u16 i;menu=0;uiDirty=1;PAL_setPalette(PAL1,colors,CPU);
    VDP_fillTileMapRect(BG_A,0,0,0,40,28);VDP_drawText("Cryptogenesis / Coxeter and lattices",1,0);VDP_drawText("BUILD " BUILD_ID,1,1);VDP_drawText(m8Names[m8Pose.item],1,2);
    VDP_drawText("STACK",1,4);VDP_drawText("/2560",12,4);VDP_drawText("FREE",22,4);
    if(m8Pose.item<6) {
        VDP_drawText("STEP",1,3);number(m8Pose.step,6,3,2);VDP_drawText("PX/U",12,3);number(m8Pose.scale,17,3,2);
        VDP_drawText("CAP",23,3);number(m8Pose.item==1 ? 64 : 256,27,3,3);
        if(m8Pose.item==1) VDP_drawText("Z6 [-1,1]^6 CLOSED PERP CUBE WINDOW",1,26);
        else VDP_drawText(m8Pose.item==5 ? "E8-CP30-1 separate30-fold plane" : m8Pose.item==3 ? "E6-CP12-1 finite roots; not weights" : m8Pose.item==4 ? "F4-CP12-1 finite roots" : "B6-CP12-1 orthonormal plane",1,26);
        VDP_drawText("L/R action U/D zoom A reset C edges",1,27);
    } else if(m8Pose.item==6) {
        const ToyLwe *t=&m8Pose.lwe;static const char *fields[4]={"a","s","e","q"};u32 mask=toy_candidates(t);u16 count=0;
        VDP_drawText("q",1,3);number(t->q,3,3,2);VDP_drawText("a",7,3);number(t->a,9,3,2);VDP_drawText("s",13,3);number(t->s,15,3,2);VDP_drawText("e",19,3);signed_number(t->e,21,3);VDP_drawText("EDIT",29,3);VDP_drawText(fields[m8Focus],34,3);
        for(i=0;i<2;i++) {
            u16 row=(u16)(6+2*i),a=(u16)((t->a+i)%t->q);
            VDP_drawText("a",1,row);number(a,3,row,2);VDP_drawText("b",8,row);number(toy_b(t,i,1),10,row,2);VDP_drawText("free",16,row);number(toy_b(t,i,0),22,row,2);VDP_drawText("raw",28,row);signed_number((s16)(a*t->s+t->e),32,row);
        }
        VDP_drawText("Residual bound +/-",1,10);number((u16)(t->e<0 ? -t->e : t->e),21,10,1);
        VDP_drawText("Candidate s fitting BOTH samples:",1,12);
        for(i=0;i<t->q;i++) if(mask&((u32)1u<<i)) { number(i,(u16)(2+3*(count%10)),(u16)(14+count/10),2);count++; }
        VDP_drawText("COUNT",1,17);number(count,7,17,2);VDP_drawText("cyan free / amber noisy",1,21);
        VDP_drawText("C field D-pad +/- A defaults",1,26);VDP_drawText("B/START labs; LWE parameters only",1,27);
    } else {
        s16 n[4];u16 d=toy_nearest(m8Pose.x,m8Pose.y,m8Pose.equivalent,n);
        VDP_drawText("Q",1,3);signed_number(m8Pose.x,3,3);signed_number(m8Pose.y,9,3);VDP_drawText("NN",16,3);signed_number(n[2],19,3);signed_number(n[3],25,3);
        VDP_drawText("Nearest i,j",1,21);signed_number(n[0],13,21);signed_number(n[1],19,21);VDP_drawText("D2",26,21);number(d,30,21,4);
        VDP_drawText(m8Pose.equivalent ? "B1(20,0) B2(26,18) SAME LATTICE" : "B1(20,0) B2(6,18) SEARCH +/-4",1,26);
        VDP_drawText("D-pad query C basis A reset B labs",1,27);
    }
    VDP_drawText("Q",1,22);VDP_drawText("PEAK",7,22);VDP_drawText("BMAX",17,22);
    VDP_drawText("BYTES",1,23);VDP_drawText("FRAMES",17,23);
    VDP_drawText("ACK",1,24);VDP_drawText("GAP",12,24);VDP_drawText("FAIL",24,24);
}
static void m8_counts(void)
{
    if(m8Pose.item<6 && !m8Menu) {
        VDP_drawText("POINTS",1,21);number(m8Points,8,21,3);VDP_drawText("EDGES",15,21);number(m8Pose.edges ? m8Edges : 0,21,21,3);
        VDP_drawText(m8Pose.item==1 ? "729 tested" : "finite",27,21);
    }
}
static void m8_cross(s16 x,s16 y,u8 color)
{
    plot_line(&drawing,(s16)(x-2),y,(s16)(x+2),y,color);plot_line(&drawing,x,(s16)(y-2),x,(s16)(y+2),color);
}
static void m8_prepare(void)
{
    u16 i;m8Pose=m8State;m8Points=0;m8Edges=0;m8Phase=0;
    if(m8Pose.item==0) {
        s16 q[8],r[8];geo_mesh(&mesh,2);
        for(i=0;i<64;i++) { cox_vertex(0,i,q);cox_action(0,m8Pose.step,q,r);cox_project(0,r,m8Pose.scale,projected.xy[i]); }
        m8Points=64;m8Edges=192;
    } else if(m8Pose.item>1 && m8Pose.item<6) m8Points=cox_count(m8_object(m8Pose.item));
    else if(m8Pose.item==6) m8Points=2;else if(m8Pose.item==7) m8Points=81;
}
static void m8_draw(void)
{
    u16 i,end,limit;s16 q[8],r[8],xy[2];
    if(m8Pose.item==0) {
        end=(u16)(work+8);if(end>256) end=256;
        for(i=work;i<end;i++) if(i<192) { if(m8Pose.edges) { u16 a=mesh.edge[i][0],b=mesh.edge[i][1];plot_line(&drawing,projected.xy[a][0],projected.xy[a][1],projected.xy[b][0],projected.xy[b][1],1); } }
        else plot_point(&drawing,projected.xy[i-192][0],projected.xy[i-192][1],2);
        work=end;if(work==256) { m8_cross(projected.xy[0][0],projected.xy[0][1],3);stage=2;work=0; }return;
    }
    if(m8Pose.item==1) {
        if(m8Phase==0) {
            end=(u16)(work+8);if(end>729) end=729;
            for(i=work;i<end;i++) {
                cox_candidate(i,q);if(!cox_window(q)) continue;
                cox_action(0,m8Pose.step,q,r);if(!cox_window(r)) { failures++;continue; }
                if(m8Points>=64) { failures++;continue; }
                { u16 j;for(j=0;j<8;j++) mesh.vertex[m8Points][j]=r[j]; }
                cox_project(0,r,m8Pose.scale,projected.xy[m8Points]);m8Points++;
            }
            work=end;if(work==729) { m8Phase=1;work=0; }return;
        }
        if(m8Phase==1) {
            limit=(u16)(m8Points*m8Points);end=(u16)(work+32);if(end>limit) end=limit;
            for(i=work;i<end;i++) {
                u16 a=(u16)(i/m8Points),b=(u16)(i%m8Points),j,d=0;if(a>=b) continue;
                for(j=0;j<6;j++) { s16 t=(s16)(mesh.vertex[a][j]-mesh.vertex[b][j]);d=(u16)(d+(t<0 ? -t : t)); }
                if(d==2) { m8Edges++;if(m8Pose.edges) plot_line(&drawing,projected.xy[a][0],projected.xy[a][1],projected.xy[b][0],projected.xy[b][1],1); }
            }
            work=end;if(work==limit) { m8Phase=2;work=0; }return;
        }
        end=(u16)(work+8);if(end>m8Points) end=m8Points;for(i=work;i<end;i++) plot_point(&drawing,projected.xy[i][0],projected.xy[i][1],2);
        work=end;if(work==m8Points) { stage=2;work=0; }return;
    }
    if(m8Pose.item<6) {
        u16 o=m8_object(m8Pose.item);end=(u16)(work+4);if(end>m8Points) end=m8Points;
        for(i=work;i<end;i++) { cox_vertex(o,i,q);cox_action(o,m8Pose.step,q,r);cox_project(o,r,m8Pose.scale,xy);plot_point(&drawing,xy[0],xy[1],2); }
        work=end;if(work==m8Points) { cox_vertex(o,0,q);cox_action(o,m8Pose.step,q,r);cox_project(o,r,m8Pose.scale,xy);m8_cross(xy[0],xy[1],3);stage=2;work=0; }return;
    }
    if(m8Pose.item==6) {
        if(work<2) {
            u16 sample=work;const ToyLwe *v=&m8Pose.lwe;s16 x=(s16)(40+sample*120),a=(s16)toy_b(v,sample,0),b=(s16)toy_b(v,sample,1);
            for(i=0;i<12;i++) { plot_line(&drawing,(s16)(x+i),120,(s16)(x+i),(s16)(120-3*a),1);plot_line(&drawing,(s16)(x+20+i),120,(s16)(x+20+i),(s16)(120-3*b),2); }work++;return;
        }stage=2;work=0;return;
    }
    end=(u16)(work+8);if(end>81) end=81;
    for(i=work;i<end;i++) { s16 a=(s16)((s16)(i/9)-4),b=(s16)((s16)(i%9)-4);plot_point(&drawing,(s16)(128+20*a+6*b),(s16)(64-18*b),1); }
    work=end;if(work==81) {
        s16 n[4],bx=(s16)(6+20*m8Pose.equivalent);(void)toy_nearest(m8Pose.x,m8Pose.y,m8Pose.equivalent,n);
        plot_line(&drawing,128,64,148,64,3);plot_line(&drawing,148,64,(s16)(148+bx),46,3);plot_line(&drawing,(s16)(148+bx),46,(s16)(128+bx),46,3);plot_line(&drawing,(s16)(128+bx),46,128,64,3);
        m8_cross((s16)(128+n[2]),(s16)(64-n[3]),2);m8_cross((s16)(128+m8Pose.x),(s16)(64-m8Pose.y),3);stage=2;work=0;
    }
}
static void m8_input(u16 pressed)
{
    if(m8Menu) {
        if(pressed&BUTTON_UP) m8Select=(u16)((m8Select+7)%8);
        if(pressed&(BUTTON_DOWN|BUTTON_C)) m8Select=(u16)((m8Select+1)%8);
        if(pressed&BUTTON_A) { m8_defaults();m8Menu=0;timingShown=0;ready=1;done=1;requested=1;return; }
        if(pressed&(BUTTON_B|BUTTON_START)) { root_menu();return; }
        if(pressed) m8_menu();return;
    }
    if(pressed&(BUTTON_B|BUTTON_START)) { m8_menu();return; }
    if(pressed&BUTTON_A) m8_defaults();
    if(m8State.item<6) {
        u16 order=(u16)(m8State.item==5 ? 30 : 12);
        if(pressed&BUTTON_RIGHT) m8State.step=(u16)((m8State.step+1)%order);
        if(pressed&BUTTON_LEFT) m8State.step=(u16)((m8State.step+order-1)%order);
        if((pressed&BUTTON_UP) && m8State.scale<52) m8State.scale=(u16)(m8State.scale+2);
        if((pressed&BUTTON_DOWN) && m8State.scale>8) m8State.scale=(u16)(m8State.scale-2);
        if(pressed&BUTTON_C) m8State.edges=(u16)!m8State.edges;
    } else if(m8State.item==6) {
        ToyLwe *v=&m8State.lwe;s16 change=(s16)((pressed&(BUTTON_RIGHT|BUTTON_UP)) ? 1 : -1);
        if(pressed&BUTTON_C) { m8Focus=(u16)((m8Focus+1)%4); }
        if(pressed&BUTTON_DIR) {
            if(m8Focus==0) v->a=lab_reduce((s16)(v->a+change),v->q);
            else if(m8Focus==1) v->s=lab_reduce((s16)(v->s+change),v->q);
            else if(m8Focus==2) { if(v->e+change>=-3 && v->e+change<=3) v->e=(s16)(v->e+change); }
            else { if((s16)v->q+change>=5 && (s16)v->q+change<=23) v->q=(u16)(v->q+change);v->a=(u16)(v->a%v->q);v->s=(u16)(v->s%v->q); }
        }
    } else {
        if((pressed&BUTTON_LEFT) && m8State.x>-32) m8State.x--;
        if((pressed&BUTTON_RIGHT) && m8State.x<32) m8State.x++;
        if((pressed&BUTTON_UP) && m8State.y<32) m8State.y++;
        if((pressed&BUTTON_DOWN) && m8State.y>-32) m8State.y--;
        if(pressed&BUTTON_C) m8State.equivalent=(u16)!m8State.equivalent;
    }
    if(pressed) requested=1;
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
    inspector.index=0;inspector.heatmap=0;inspector.canonical=0;inspector.mode=0;
    inspector.modulus=12;inspector.factor=5;inspector.exponent=3;inspector.operand=5;
    m4Eta=2;m4Stage=0;m4Inverse=0;m4Ordinal=0;m4Checked=0;
    m8Select=0;m8Menu=1;m8Focus=0;
    m5Fixture=0;m5Checked=0;m5Mode=0;m5_end();m7_end();m6Cached=0;m6Need=0;m6UI=0;m6Focus=0;
    inspectorPose=inspector;polyChecked=0;poly_demo(&polyData.p[0]);poly_encode12(polyEncoded,&polyData.p[0]);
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
        if(m6Erase) { lab_clear(&drawing,sizeof(drawing));lab_clear(&projected,sizeof(projected));lab_clear(&batch,sizeof(batch));upload_init(&batch);plot_init(&surface);m6Erase=0; }
        if(inputPending) { dt=now-inputAt; if(dt>response) response=(u16)(dt>65535 ? 65535 : dt); inputPending=0; }
        dt=now-lastPoll;lastPoll=now;if(dt>gap) gap=(u16)(dt>65535 ? 65535 : dt);
        state=JOY_readJoypad(JOY_1);pressed=state & (u16)~old;old=state;
        if(pressed) { inputAt=now;inputPending=1; }
        if(menu==2) {
            if(pressed&BUTTON_UP) { rootChoice=(u16)((rootChoice+13)%14);root_menu(); }
            if(pressed&(BUTTON_DOWN|BUTTON_C)) { rootChoice=(u16)((rootChoice+1)%14);root_menu(); }
            if(pressed&BUTTON_A) {
                if(rootChoice==2) { if(view) hasScene=0;view=0;show_menu();menu_marker(); }
                else if(rootChoice>=4) {
                    if(rootChoice>=7) {
                        if(rootChoice==13) { view=13;hasScene=1;m8_menu(); }
                        else if(rootChoice==12) { m7_end();view=12;hasScene=1;menu=0;timingShown=1;m7_show(); }
                        else if(rootChoice==11) m6_begin();
                        else if(rootChoice==10) { view=10;menu=0;hasScene=1;timingShown=1;m5Checked=0;m5Mode=0;m5_screen(); }
                        else if(rootChoice==9) { view=9;menu=0;hasScene=1;timingShown=1;m4Checked=0;m4_results_screen(); }
                        else enter_geometry(rootChoice);
                    } else if(rootChoice==6) { view=6;menu=0;hasScene=1;timingShown=1;polyChecked=0;polynomial_results(); }
                    else { if(rootChoice==4) { poly_demo(&polyData.p[0]);poly_encode12(polyEncoded,&polyData.p[0]); } enter_geometry(rootChoice); }
                } else enter_geometry((u16)(rootChoice==0 ? 1 : rootChoice==1 ? 2 : 3));
            } else if((pressed&(BUTTON_B|BUTTON_START)) && hasScene) { if(view==13) m8_menu();else if(view==12) m7_show();else if(view==11) { if(!m6Cached) m6Need=1;m6UI=0;timingShown=0;ready=1;done=1;requested=1;m6_show(); }else if(view==10) { m5Mode=0;m5_screen(); }else if(view==9) m4_results_screen();else if(view==6) polynomial_results();else if(view==3 && timingShown) timing_screen();else if(view) geometry_screen();else show_plot(); }
        } else if(!menu && view) {
            if(view==13) m8_input(pressed);
            else if(view==12) m7_input(pressed);
            else if(view==11) m6_input(pressed);
            else if(view==10) m5_input(pressed);
            else if(view==9) {
                if(pressed&(BUTTON_B|BUTTON_START)) root_menu();
                else if(pressed&BUTTON_A) { m4Checked=0;m4_results_screen(); }
            } else if(view==6) {
                if(pressed&(BUTTON_B|BUTTON_START)) root_menu();
                else if(pressed&BUTTON_A) { polyChecked=0;polynomial_results(); }
            } else if(timingShown) {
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
        if(!menu && view && !timingShown && !(view==11 && m6Need)) {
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
            if(view==11 && !m6_keys()) failures++;
        }
        upload_prepare(&batch,&surface);
        if(batch.count>peak) peak=batch.count;
        for(i=0;i<batch.count;i++) {
            if(!DMA_queueDma(DMA_VRAM,&batch.snapshot[i*16],(u16)((PLOT_BASE+batch.ids[i])*32),16,2)) {
                failures++; upload_retry(&batch,&surface,i);break;
            }
        }
        if(!view) scene_queued(&scene,&surface,&batch);
        if(!menu && view!=6 && view!=9 && view!=10 && !(view==11 && m6Need) && !timingShown && (uiDirty || pressed || (state&BUTTON_DIR) || !(now&7))) { status();if(view==13) m8_counts();uiDirty=0; }
        if(!menu && view==3 && ready && !batch.count && !timingDone) benchmark();
        if(!menu && view==6 && !batch.count && !plot_pending(&surface) && !polyChecked) polynomial_checks();
        if(!menu && view==11 && ready && !requested && !m6Need && m6WantInspect) {
            m6WantInspect=0;m6UI=2;timingShown=1;m6_show();
        }
        if(!menu && view==11 && m6Need && !batch.count && !plot_pending(&surface) && (ready || timingShown)) m6_run();
        if(!menu && view==10 && !batch.count && !plot_pending(&surface) && !m5Checked) m5_run();
        if(!menu && view==9 && !batch.count && !plot_pending(&surface) && !m4Checked) m4_checks();
    }
    return 0;
}
