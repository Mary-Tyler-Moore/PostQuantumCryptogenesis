#include "n10_gallery.h"
#include "coxeter.h"
#include "geometry.h"
#include <string.h>
static void put16(uint8_t *p,uint16_t n){p[0]=(uint8_t)(n>>8);p[1]=(uint8_t)n;}
static void put32(uint8_t *p,uint32_t n){put16(p,(uint16_t)(n>>16));put16(p+2,(uint16_t)n);}
static uint8_t selected(uint16_t step){
 int16_t q[8],r[8];uint16_t j;uint8_t id=0;
 cox_vertex(0,0,q);cox_action(0,step,q,r);
 for(j=0;j<6;j++)if(r[j]>0)id=(uint8_t)(id|(1u<<j));
 return id;
}
static void header(N10Gallery *s,uint8_t scene,uint8_t *out){
 memset(out,0,16);out[0]=1;out[1]=scene;
 out[2]=(uint8_t)(scene==1?s->step:scene==3?s->sides:0);
 out[3]=scene==1?selected(s->step):255;
 put16(out+4,s->points);put16(out+6,s->edges);
 put32(out+8,s->vblank);put32(out+12,s->generation);
}
void n10_gallery_init(N10Gallery *s){memset(s,0,sizeof(*s));s->sides=3;}
void n10_gallery_orbit(N10Gallery *s,uint8_t direction,uint32_t now,uint8_t out[16]){
 s->step=(uint16_t)((s->step+(direction==1?1u:direction==2?11u:0u))%12u);
 s->vblank=now;s->generation++;s->points=64;s->edges=192;header(s,1,out);
}
void n10_gallery_prepare(N10Gallery *s,uint8_t scene,uint8_t sides,uint32_t now){
 int16_t q[8],xy[2],patch[64][8];uint16_t i,j,k,n=0,e=0,at;
 s->scene=scene;s->sides=sides;s->vblank=now;s->generation++;
 memset(s->wire,0,sizeof(s->wire));
 if(scene==1){
  n=64;
  for(i=0;i<n;i++){cox_vertex(0,i,q);cox_project(0,q,48,xy);put16(s->wire+16+i*4,(uint16_t)xy[0]);put16(s->wire+18+i*4,(uint16_t)xy[1]);}
  at=(uint16_t)(16+4*n);
  for(i=0;i<n;i++)for(j=0;j<6;j++)if(!(i&(1u<<j))){s->wire[at+2*e]=(uint8_t)i;s->wire[at+2*e+1]=(uint8_t)(i|(1u<<j));e++;}
 }else if(scene==2){
  for(i=0;i<729;i++){
   cox_candidate(i,q);if(!cox_window(q))continue;
   if(n>=64)break;
   for(j=0;j<8;j++)patch[n][j]=q[j];
   cox_project(0,q,24,xy);put16(s->wire+16+n*4,(uint16_t)xy[0]);put16(s->wire+18+n*4,(uint16_t)xy[1]);n++;
  }
  at=(uint16_t)(16+4*n);
  for(i=0;i<n;i++)for(j=(uint16_t)(i+1);j<n;j++){
   uint16_t d=0;for(k=0;k<6;k++){int16_t delta=(int16_t)(patch[i][k]-patch[j][k]);d=(uint16_t)(d+(delta<0?-delta:delta));}
   if(d==2&&e<192){s->wire[at+2*e]=(uint8_t)i;s->wire[at+2*e+1]=(uint8_t)j;e++;}
  }
 }else{
  n=sides;
  for(i=0;i<n;i++){
   uint16_t angle=(uint16_t)(((uint32_t)i*256u+n/2u)/n);
   xy[0]=(int16_t)(128+geo_round((int32_t)geo_sin(angle)*40,16384));
   xy[1]=(int16_t)(64-geo_round((int32_t)geo_sin((uint16_t)(angle+64))*40,16384));
   put16(s->wire+16+i*4,(uint16_t)xy[0]);put16(s->wire+18+i*4,(uint16_t)xy[1]);
  }
  at=(uint16_t)(16+4*n);e=n;
  for(i=0;i<n;i++){s->wire[at+2*i]=(uint8_t)i;s->wire[at+2*i+1]=(uint8_t)((i+1)%n);}
 }
 s->points=n;s->edges=e;s->length=(uint16_t)(scene==1?656:scene==2?480:112);
 header(s,scene,s->wire);
}

void n10_gallery_wireframe(N10Gallery *s,uint8_t scene,uint8_t direction,uint8_t plane,uint8_t full,uint32_t now){
 uint16_t slot=(uint16_t)(scene-4),i,at;
 /* M2 uses +/-16 per settled pose, with all dim*(dim-1)/2 planes. */
 s->angle[slot]=(uint16_t)((s->angle[slot]+(direction==1?16u:direction==2?240u:0u))&255u);
 s->plane[slot]=plane;s->scene=scene;s->vblank=now;s->generation++;
 geo_mesh(&s->mesh,(uint16_t)(scene==4?0:2));
 geo_cache(&s->mesh,&s->projection,s->angle[slot],plane,10);
 s->points=s->mesh.vertices;s->edges=s->mesh.edges;
 memset(s->wire,0,sizeof(s->wire));header(s,scene,s->wire);
 s->wire[0]=2;s->wire[2]=(uint8_t)s->angle[slot];s->wire[3]=plane;
 for(i=0;i<s->points;i++){
  put16(s->wire+16+i*4,(uint16_t)s->projection.xy[i][0]);
  put16(s->wire+18+i*4,(uint16_t)s->projection.xy[i][1]);
 }
 at=(uint16_t)(16+s->points*4);
 if(full)for(i=0;i<s->edges;i++){
  s->wire[at+2*i]=s->mesh.edge[i][0];s->wire[at+2*i+1]=s->mesh.edge[i][1];
 }
 s->length=(uint16_t)(scene==4?(full?240:128):(full?656:272));
}
