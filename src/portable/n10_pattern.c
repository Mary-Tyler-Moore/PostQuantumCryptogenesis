#include "n10_pattern.h"
#include "coxeter.h"
#include <string.h>
static void put16(uint8_t *p,uint16_t n){p[0]=(uint8_t)(n>>8);p[1]=(uint8_t)n;}
static uint16_t get16(const uint8_t *p){return (uint16_t)(((uint16_t)p[0]<<8)|p[1]);}
static void put32(uint8_t *p,uint32_t n){put16(p,(uint16_t)(n>>16));put16(p+2,(uint16_t)n);}
void n10_pattern_init(N10Pattern *s){memset(s,0,sizeof(*s));s->size=8;}
int n10_pattern_build(N10Pattern *s,uint8_t mode,int16_t shift,uint16_t size,uint8_t seed,uint8_t edges,uint32_t now){
 uint16_t i,j,k,n=0,e=0,dep=0,oldn=s->points,at,source=0;int16_t q[8],xy[2];uint8_t was[92],present[92];
 static const uint8_t weights[4]={1,2,3,6};
 if(mode>1||shift<-4||shift>4||size<6||size>10||seed>3||edges>1)return 0;
 memset(was,0,sizeof(was));memset(present,0,sizeof(present));
 for(i=0;i<oldn;i++){uint16_t id=get16(s->wire+32+i*8);s->old[i]=id;was[id>>3]|=(uint8_t)(1u<<(id&7));}
 memset(s->wire,0,sizeof(s->wire));
 for(i=0;i<729;i++){
  uint16_t weight=0;cox_candidate(i,q);for(j=0;j<6;j++)if(q[j])weight++;
  if(mode?weight!=weights[seed]:!cox_window_adjust(q,shift,size))continue;
  if(n>=N10_PATTERN_POINTS)return 0;
  present[i>>3]|=(uint8_t)(1u<<(i&7));cox_project(0,q,24,xy);at=(uint16_t)(32+n*8);
  put16(s->wire+at,i);put16(s->wire+at+2,(uint16_t)xy[0]);put16(s->wire+at+4,(uint16_t)xy[1]);
  s->wire[at+6]=(uint8_t)(!oldn||(was[i>>3]&(1u<<(i&7)))?1:3);
  for(j=0;j<6;j++)s->coords[n][j]=(int8_t)q[j];
  n++;
 }
 at=(uint16_t)(32+8*n);
 for(i=0;i<n;i++)for(j=(uint16_t)(i+1);j<n;j++){
  uint16_t distance=0;
  for(k=0;k<6;k++){int16_t delta=(int16_t)(s->coords[i][k]-s->coords[j][k]);distance=(uint16_t)(distance+(mode?delta*delta:(delta<0?-delta:delta)));}
  /* Window edges: 6D Manhattan q2 distance2. Seed edges: shortest squared
   * Euclidean q2 distance8 (k1/2/3),16 (k6). No projection-distance rule. */
  if(distance==(mode?(seed==3?16:8):2)){
   source++;if(edges){if(e>=1536)return 0;s->wire[at+2*e]=(uint8_t)i;s->wire[at+2*e+1]=(uint8_t)j;e++;}
  }
 }
 at=(uint16_t)(at+2*e);
 for(i=0;i<oldn;i++){uint16_t id=s->old[i];if(!(present[id>>3]&(1u<<(id&7)))){cox_candidate(id,q);cox_project(0,q,24,xy);put16(s->wire+at+dep*6,id);put16(s->wire+at+dep*6+2,(uint16_t)xy[0]);put16(s->wire+at+dep*6+4,(uint16_t)xy[1]);dep++;}}
 s->points=n;s->edges=e;s->departures=dep;s->length=(uint16_t)((at+dep*6+15u)&~15u);if(s->length>N10_PATTERN_MAX)return 0;
 s->shift=shift;s->size=size;s->seed=seed;s->mode=mode;s->edges_visible=edges;s->generation++;s->departures_visible=(uint8_t)(dep!=0);
 s->wire[0]=1;s->wire[1]=6;s->wire[2]=mode;s->wire[3]=seed;s->wire[4]=(uint8_t)(shift+4);s->wire[5]=(uint8_t)size;s->wire[6]=edges;
 put16(s->wire+8,n);put16(s->wire+10,e);put16(s->wire+12,dep);put16(s->wire+14,s->length);put32(s->wire+16,s->generation);put32(s->wire+20,now);put16(s->wire+24,source);
 return 1;
}
