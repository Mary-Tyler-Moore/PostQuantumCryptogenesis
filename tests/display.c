#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/portable/scenes.h"
static Plot p;
static Upload q;
static uint8_t vram[PLOT_BYTES];
static unsigned checks;
#define CHECK(c) do { checks++; if(!(c)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c); exit(1); } } while(0)
static void blank(void) { plot_init(&p); memset(p.dirty,0,64); }
static void copy_batch(void)
{
    uint16_t i; const uint8_t *s=(const uint8_t *)q.snapshot;
    for(i=0;i<q.count;i++) memcpy(vram+q.ids[i]*32,s+i*32,32);
    upload_complete(&q);
}
static void full_line(int16_t ax,int16_t ay,int16_t bx,int16_t by,int mode,int k)
{
    unsigned x,y;blank();plot_line(&p,ax,ay,bx,by,2);
    for(y=0;y<128;y++) for(x=0;x<256;x++) {
        int on=mode==0 ? y==(unsigned)k : mode==1 ? x==(unsigned)k : mode==2 ? x==y : mode==3 ? x+y==127 : 0;
        CHECK(plot_get(&p,(uint16_t)x,(uint16_t)y)==(on ? 2 : 0));
    }
}
static void fixtures(void)
{
    unsigned i; uint8_t expected[64];
    full_line(-2048,20,2048,20,0,20); /* left and right */
    full_line(40,2048,40,-2048,1,40); /* bottom and top, reversed */
    full_line(-100,-100,300,300,2,0);
    full_line(-100,227,227,-100,3,0);
    full_line(-1,-30,-1,170,4,0);full_line(256,-20,256,200,4,0);
    full_line(-20,-1,300,-1,4,0);full_line(-20,128,300,128,4,0);
    blank();plot_line(&p,7,7,7,7,3);CHECK(plot_get(&p,7,7)==3);CHECK(plot_pending(&p)==1);
    CHECK(p.pixels[31]==3); /* high nibble untouched, bottom-right pixel */
    plot_point(&p,8,7,2);CHECK(p.pixels[60]==0x20);CHECK(plot_pending(&p)==2);
    plot_point(&p,7,8,1);CHECK(p.pixels[1027]==1);CHECK(plot_pending(&p)==3);
    memset(expected,0,64);expected[0]=3;expected[4]=1;CHECK(memcmp(expected,p.dirty,64)==0);
    plot_point(&p,-1,0,3);plot_point(&p,256,127,3);CHECK(plot_pending(&p)==3);
    plot_clear(&p,0);for(i=0;i<PLOT_BYTES;i++) CHECK(p.pixels[i]==0);
    memset(p.dirty,0,64);plot_clear(&p,0);CHECK(plot_pending(&p)==0);
    plot_clear(&p,15);for(i=0;i<PLOT_BYTES;i++) CHECK(p.pixels[i]==255);
    CHECK(plot_pending(&p)==512);
    plot_axes(&p);CHECK(plot_get(&p,0,64)==1);CHECK(plot_get(&p,128,127)==1);
    blank();plot_line(&p,-1,-1,-1,-1,3);CHECK(plot_pending(&p)==0);
}
static void queues(void)
{
    uint8_t saved[1024];unsigned steps=0;
    plot_init(&p);upload_init(&q);memset(vram,255,sizeof(vram));
    upload_prepare(&q,&p);CHECK(q.count==32);CHECK(plot_pending(&p)==480);
    memcpy(saved,q.snapshot,sizeof(saved));
    plot_point(&p,0,0,2);CHECK(memcmp(saved,q.snapshot,sizeof(saved))==0);CHECK(plot_pending(&p)==481);
    upload_prepare(&q,&p);CHECK(q.count==32); /* cannot overwrite a live snapshot */
    copy_batch();
    while(plot_pending(&p)) { upload_prepare(&q,&p);CHECK(q.count<=32);copy_batch();CHECK(++steps<20); }
    CHECK(memcmp(p.pixels,vram,PLOT_BYTES)==0);CHECK(vram[0]==0x20);
    plot_clear(&p,1);plot_invalidate(&p);upload_prepare(&q,&p);
    upload_retry(&q,&p,10);CHECK(q.count==10);CHECK(plot_pending(&p)==502);copy_batch();
    /* Replace the entire view while bytes from its previous view are queued. */
    upload_prepare(&q,&p);plot_clear(&p,2);CHECK(q.count==32);copy_batch();
    while(plot_pending(&p)) { upload_prepare(&q,&p);copy_batch(); }
    CHECK(memcmp(p.pixels,vram,PLOT_BYTES)==0);
    for(steps=0;steps<PLOT_BYTES;steps++) CHECK(vram[steps]==0x22);
}
static void publication(void)
{
    Plot source;uint8_t saved[sizeof(q.snapshot)];
    plot_init(&p);plot_init(&source);upload_init(&q);
    while(plot_pending(&p)) { upload_prepare(&q,&p);upload_complete(&q); }
    plot_point(&source,7,7,2);plot_copy_tile(&p,&source,0);
    CHECK(plot_get(&p,7,7)==2);CHECK(plot_pending(&p)==1);
    upload_prepare(&q,&p);memcpy(saved,q.snapshot,sizeof saved);
    plot_point(&source,7,7,3);plot_copy_tile(&p,&source,0);
    CHECK(memcmp(saved,q.snapshot,sizeof saved)==0);CHECK(plot_pending(&p)==1);
    upload_complete(&q);upload_prepare(&q,&p);upload_complete(&q);
    plot_copy_tile(&p,&source,0);CHECK(plot_pending(&p)==0);
}
static void scene_test(unsigned id,const char *dir)
{
    Scene s;unsigned frames=0,x,y;int done=0;char path[512];FILE *f;
    plot_init(&p);upload_init(&q);scene_begin(&s,&p,(uint16_t)id);
    for(;;) {
        copy_batch();
        if(!done) done=scene_step(&s,&p);
        if(done && !plot_pending(&p)) break;
        upload_prepare(&q,&p);scene_queued(&s,&p,&q);CHECK(++frames<300);
    }
    CHECK(memcmp(p.pixels,vram,PLOT_BYTES)==0);
    for(y=0;y<128;y++) for(x=0;x<256;x++) {
        unsigned expected=0;
        if(id==1) expected=y==(128-(3*x)%128)%128 ? 1+x%2 : 0;
        if(id==2) expected=x%8==0 ? 2 : 1+y%2;
        if(id==3) expected=x<8 && y<32 ? 2 : 1;
        if(id==4) { if(x==0 || x==255 || y==0 || y==127) expected=1; if(x==64+y || x+y==191) expected=2; }
        if(id) CHECK(plot_get(&p,(uint16_t)x,(uint16_t)y)==expected);
    }
    if(dir) {
        snprintf(path,sizeof(path),"%s/scene-%u.tiles",dir,id);f=fopen(path,"wb");CHECK(f!=NULL);CHECK(fwrite(p.pixels,1,PLOT_BYTES,f)==PLOT_BYTES);fclose(f);
        snprintf(path,sizeof(path),"%s/scene-%u.pgm",dir,id);f=fopen(path,"wb");CHECK(f!=NULL);fprintf(f,"P5\n256 128\n255\n");
        for(y=0;y<128;y++) for(x=0;x<256;x++) fputc(plot_get(&p,(uint16_t)x,(uint16_t)y),f);
        fclose(f);
    }
    printf("scene %u: PASS, %u upload iterations, settled pixels verified%s\n",id,frames,id ? " independently" : " against tested raster primitives");
}
int main(int argc,char **argv)
{
    unsigned i;fixtures();queues();publication();for(i=0;i<5;i++) scene_test(i,argc>1 ? argv[1] : NULL);
    printf("M1 display: PASS, %u assertions (pixels, packing, dirty bits, queue lifetime, retry, scene replacement)\n",checks);
    return 0;
}
