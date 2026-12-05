#include "scenes.h"
void scene_begin(Scene *s,Plot *p,uint16_t id)
{
    s->id=id; s->step=0; s->batches=0; s->cleared=0;
    plot_invalidate(p);
}
int scene_step(Scene *s,Plot *p)
{
    uint16_t i,k; int16_t x,y;
    if(s->cleared<16) {
        for(i=0;i<32;i++) plot_tile(p,(uint16_t)(s->cleared*32+i),(uint8_t)(s->id==3 ? 1 : 0));
        s->cleared++; return 0;
    }
    if(s->id==0) {
        switch(s->step++) {
        case 0: plot_axes(p); break;
        case 1:
            for(i=16;i<256;i+=16) plot_line(p,(int16_t)i,62,(int16_t)i,66,1);
            for(i=16;i<128;i+=16) plot_line(p,126,(int16_t)i,130,(int16_t)i,1);
            break;
        case 2: plot_line(p,-64,16,319,112,2); break;
        case 3: plot_line(p,16,-48,240,176,2); break;
        case 4: plot_line(p,-32,112,288,16,1); break;
        default: return 1;
        }
        return 0;
    }
    if(s->id==1) {
        if(s->step>=16) return 1;
        for(i=0;i<32;i++) { k=(uint16_t)(s->step*32+i); x=(int16_t)((k*73u)%256); y=(int16_t)((k*37u)%128); plot_point(p,x,y,(uint8_t)(1+k%2)); }
        s->step++; return s->step==16;
    }
    if(s->id==2) {
        if(s->step>=160) return 1;
        k=s->step++;
        if(k<128) plot_line(p,-32,(int16_t)k,287,(int16_t)k,(uint8_t)(1+k%2));
        else { x=(int16_t)((k-128)*8); plot_line(p,x,-32,x,159,2); }
        return s->step==160;
    }
    if(s->id==3) { s->step=1; return 1; }
    /* Replace scattered bands with the final view while snapshots are pending. */
    if(s->step<8) {
        for(i=0;i<32;i++) plot_tile(p,(uint16_t)((s->step*73+i)%512),(uint8_t)(s->step%2+1));
    } else if(s->step<24) {
        for(i=0;i<32;i++) plot_tile(p,(uint16_t)((s->step-8)*32+i),0);
    } else switch(s->step) {
    case 24: plot_line(p,-20,0,275,0,1);break;
    case 25: plot_line(p,-20,127,275,127,1);break;
    case 26: plot_line(p,0,-20,0,147,1);break;
    case 27: plot_line(p,255,-20,255,147,1);break;
    case 28: plot_line(p,64,0,191,127,2);break;
    case 29: plot_line(p,191,0,64,127,2);break;
    default: return 1;
    }
    s->step++;
    return s->step==30;
}

void scene_queued(Scene *s,Plot *p,const Upload *q)
{
    if(s->id==3 && q->count && s->batches<4) {
        /* Queue scan starts at zero on scene entry. Rewrite the just-queued
         * first tile; snapshot must remain intact and this edit must recur. */
        plot_tile(p,q->ids[0],2); s->batches++;
    }
}
