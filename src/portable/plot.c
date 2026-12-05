#include "plot.h"
static void dirty(Plot *p, uint16_t tile) { p->dirty[tile >> 3] |= (uint8_t)(1u << (tile & 7)); }
void plot_invalidate(Plot *p) { uint16_t i; for(i=0;i<64;i++) p->dirty[i]=255; }
void plot_init(Plot *p) { uint16_t i; for(i=0;i<PLOT_BYTES;i++) p->pixels[i]=0; plot_invalidate(p); }
void plot_tile(Plot *p, uint16_t tile, uint8_t color)
{
    uint16_t i; uint8_t changed=0,b=(uint8_t)((color & 15u)*17u);
    if(tile>=PLOT_TILES) return;
    for(i=0;i<32;i++) if(p->pixels[tile*32+i]!=b) { p->pixels[tile*32+i]=b; changed=1; }
    if(changed) dirty(p,tile);
}
void plot_clear(Plot *p, uint8_t color)
{ uint16_t i; for(i=0;i<PLOT_TILES;i++) plot_tile(p,i,color); }
static uint16_t address(uint16_t x,uint16_t y) { return (uint16_t)(((y/8)*32+x/8)*32+(y&7)*4+(x&7)/2); }
uint8_t plot_get(const Plot *p, uint16_t x, uint16_t y)
{
    uint8_t b=p->pixels[address(x,y)]; return (uint8_t)((x&1) ? b&15u : b>>4);
}
void plot_point(Plot *p, int16_t x, int16_t y, uint8_t color)
{
    uint16_t a; uint8_t b;
    if(x<0 || x>=PLOT_W || y<0 || y>=PLOT_H) return;
    a=address((uint16_t)x,(uint16_t)y); color &=15;
    b=(uint8_t)((x&1) ? (p->pixels[a]&240u)|color : (p->pixels[a]&15u)|(color<<4));
    if(b!=p->pixels[a]) { p->pixels[a]=b; dirty(p,a/32); }
}
static unsigned outcode(int32_t x,int32_t y)
{ return (x<0 ? 1u : x>255 ? 2u : 0u) | (y<0 ? 4u : y>127 ? 8u : 0u); }
void plot_line(Plot *p, int16_t ax, int16_t ay, int16_t bx, int16_t by, uint8_t color)
{
    int32_t x0=ax,y0=ay,x1=bx,y1=by,x,y,dx,dy,sx,sy,err,e2;
    unsigned a,b,c;
    /* Cohen-Sutherland; products at most 4096*4096, within int32_t.
     * Intersections round toward zero (C99 division), then integer Bresenham. */
    for(;;) {
        a=outcode(x0,y0); b=outcode(x1,y1);
        if(!(a|b)) break;
        if(a&b) return;
        c=a ? a : b;
        if(c&4) { y=0; x=x0+(x1-x0)*(y-y0)/(y1-y0); }
        else if(c&8) { y=127; x=x0+(x1-x0)*(y-y0)/(y1-y0); }
        else if(c&2) { x=255; y=y0+(y1-y0)*(x-x0)/(x1-x0); }
        else { x=0; y=y0+(y1-y0)*(x-x0)/(x1-x0); }
        if(c==a) { x0=x; y0=y; } else { x1=x; y1=y; }
    }
    dx=x1>x0 ? x1-x0 : x0-x1; dy=y1>y0 ? y0-y1 : y1-y0;
    sx=x0<x1 ? 1 : -1; sy=y0<y1 ? 1 : -1; err=dx+dy;
    for(;;) {
        plot_point(p,(int16_t)x0,(int16_t)y0,color);
        if(x0==x1 && y0==y1) break;
        e2=2*err;
        if(e2>=dy) { err+=dy; x0+=sx; }
        if(e2<=dx) { err+=dx; y0+=sy; }
    }
}
void plot_axes(Plot *p) { plot_line(p,0,64,255,64,1); plot_line(p,128,0,128,127,1); }
uint16_t plot_pending(const Plot *p)
{
    uint16_t i,n=0; unsigned b;
    for(i=0;i<64;i++) for(b=0;b<8;b++) if(p->dirty[i]&(1u<<b)) n++;
    return n;
}

void plot_copy_tile(Plot *dst,const Plot *src,uint16_t tile)
{
    uint16_t i;uint8_t changed=0;
    if(tile>=PLOT_TILES) return;
    for(i=0;i<32;i++) if(dst->pixels[tile*32+i]!=src->pixels[tile*32+i]) {
        dst->pixels[tile*32+i]=src->pixels[tile*32+i];changed=1;
    }
    if(changed) dirty(dst,tile);
}
