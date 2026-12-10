#include "n10_geometry.h"
#include <string.h>
static void put16(uint8_t *p,uint16_t n){p[0]=(uint8_t)(n>>8);p[1]=(uint8_t)n;}
static void put32(uint8_t *p,uint32_t n){put16(p,(uint16_t)(n>>16));put16(p+2,(uint16_t)n);}
void n10_geometry_init(N10Geometry *s){
    memset(s,0,sizeof(*s));geo_mesh(&s->mesh,1);
    geo_cache(&s->mesh,&s->projection,0,2,4);
}
void n10_geometry_update(N10Geometry *s,uint8_t advance,uint8_t plane,uint32_t now){
    n10_geometry_step(s,advance?1:0,plane,now);
}
void n10_geometry_step(N10Geometry *s,int16_t direction,uint8_t plane,uint32_t now){
    s->plane=plane;s->angle=(uint16_t)((s->angle+(direction<0?248u:direction>0?8u:0u))&255u);
    s->vblank=now;s->generation++;
    geo_cache(&s->mesh,&s->projection,s->angle,(uint16_t)(plane?0:2),4);
}
void n10_geometry_snapshot(const N10Geometry *s,uint8_t out[80]){
    uint16_t i;memset(out,0,80);
    for(i=0;i<16;i++){put16(out+i*4,(uint16_t)s->projection.xy[i][0]);put16(out+i*4+2,(uint16_t)s->projection.xy[i][1]);}
    put16(out+64,s->angle);put16(out+66,s->plane);
    put32(out+68,s->vblank);put32(out+72,s->generation);
}
