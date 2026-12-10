#include "web_lab.h"
#include "m05_fixtures.h"
#include "m07_fixtures.h"
#include "m04_fixtures.h"
#include <string.h>
void web_put16(uint8_t *p,uint16_t n){p[0]=(uint8_t)(n>>8);p[1]=(uint8_t)n;}
void web_put32(uint8_t *p,uint32_t n){web_put16(p,(uint16_t)(n>>16));web_put16(p+2,(uint16_t)n);}
int web_lab_valid(const uint8_t a[6]){
 if(a[0]==7)return a[1]<=2&&!a[2]&&!a[3]&&!a[4]&&!a[5];
 if(a[0]==8)return !a[1]&&a[2]<64&&a[3]<3&&!a[4]&&!a[5];
 if(a[0]==9)return a[1]<2&&a[2]<7&&a[3]<128&&!a[4]&&!a[5];
 return a[0]>=10&&a[0]<=14&&!a[1]&&!a[2]&&!a[3]&&!a[4]&&!a[5];
}
static void generate(WebLab *s){
 lab_keygen(s->ek,s->dk,m05_fixtures[0].d,m05_fixtures[0].z,&s->work.keygen);
 s->checked=(uint16_t)(lab_compare(s->ek,m05_fixtures[0].ek,800)==800&&lab_compare(s->dk,m05_fixtures[0].dk,1632)==1632);
 s->stage=1;s->derived=0;s->enc_ok=0;
}
int web_lab_action(WebLab *s,const uint8_t a[6],uint32_t now){
 uint16_t i,l;int32_t sum[2];int16_t xy[2];KeyView view;Butterfly b;Polynomial demo;
 if(!web_lab_valid(a))return 0;
 if(a[0]==7&&a[1]&&s->stage!=a[1])return 0;
 s->scene=a[0];s->generation++;s->length=64;
 memset(s->wire,0,sizeof(s->wire));s->wire[0]=1;s->wire[1]=a[0];
 web_put32(s->wire+8,s->generation);web_put32(s->wire+16,now);
 if(a[0]==7){
  s->derived=0;
  if(!a[1]){lab_clear(s->ek,sizeof(s->ek));lab_clear(s->dk,sizeof(s->dk));lab_clear(s->cipher,sizeof(s->cipher));lab_clear(s->secret,sizeof(s->secret));generate(s);}
  else if(a[1]==1){
   s->enc_ok=(uint16_t)(!kem_encaps(s->cipher,768,s->secret[0],32,s->ek,800,m07_m,32,&s->work.kem)&&lab_compare(s->secret[0],m07_k,32)==32);
   s->wire[43]=(uint8_t)(lab_compare(s->cipher,m07_c,768)==768);s->stage=2;
  }else{
   /* Interactive decapsulation consumes the console's generated ciphertext. */
   s->wire[42]=(uint8_t)(!kem_decaps(s->secret[1],32,s->dk,1632,s->cipher,768,&s->work.kem)&&lab_compare(s->secret[1],m07_k,32)==32);
   s->wire[43]=(uint8_t)(lab_compare(s->cipher,m07_c,768)==768);
   i=lab_compare(s->secret[0],s->secret[1],32);web_put16(s->wire+6,i);
   sponge_hash(&s->work.geo.sponge,0,SPONGE_BACKEND,s->wire+24,8,s->secret[0],32);
   sponge_hash(&s->work.geo.sponge,0,SPONGE_BACKEND,s->wire+32,8,s->secret[1],32);
   lab_clear(&s->work,sizeof(s->work));s->stage=3;
  }
  s->wire[2]=(uint8_t)s->stage;s->wire[40]=(uint8_t)s->checked;s->wire[41]=(uint8_t)s->enc_ok;
 }else if(a[0]==8){
  s->wire[3]=(uint8_t)s->checked;
  if(!s->checked)generate(s);
  if(!s->derived){key_geometry_derive(&s->work.geo.data,m05_fixtures[0].d,s->ek,&s->work.geo.sponge,&s->work.geo.tmp,s->work.geo.seeds);s->derived=1;}
  s->point=a[2];s->layer=a[3];key_view_default(&view);
  web_put16(s->wire+20,s->point);web_put16(s->wire+22,(uint16_t)(s->point/32));web_put16(s->wire+24,(uint16_t)((s->point%32)*8));web_put16(s->wire+26,s->layer);
  for(i=0;i<8;i++)web_put16(s->wire+32+2*i,(uint16_t)key_source(&s->work.geo.data,s->layer,(uint16_t)(s->point/32),(uint16_t)((s->point%32)*8+i)));
  for(l=0;l<3;l++)for(i=0;i<64;i++){key_group_sum(&s->work.geo.data,l,i,sum);key_screen(sum,&view,l,xy);web_put16(s->wire+64+l*256+i*4,(uint16_t)xy[0]);web_put16(s->wire+66+l*256+i*4,(uint16_t)xy[1]);}
  s->length=832;
 }else if(a[0]==9){
  s->derived=0;
  poly_demo(&demo);
  for(i=0;i<256;i++)s->work.ntt.c[i]=a[1]?m04_forward_demo[i]:demo.c[i];
  for(i=0;i<a[2];i++)ntt_stage(&s->work.ntt,i,a[1]);
  ntt_inspect(&s->work.ntt,a[2],a[1],a[3],&b);
  s->wire[2]=a[1];s->wire[3]=a[2];web_put16(s->wire+20,a[3]);
  web_put16(s->wire+32,b.first);web_put16(s->wire+34,b.second);web_put16(s->wire+36,b.twiddle);
  web_put16(s->wire+38,b.in0);web_put16(s->wire+40,b.in1);web_put16(s->wire+42,b.out0);web_put16(s->wire+44,b.out1);
  for(i=0;i<256;i++)web_put16(s->wire+64+2*i,s->work.ntt.c[i]);
  s->length=576;
 }else{s->graphics_done=0;s->length=1088;}
 web_put16(s->wire+4,s->length);return 1;
}
void web_lab_plot(WebLab *s,Plot *p){
 uint16_t i;KeyView view;
 plot_clear(p,0);
 if(s->scene==8){key_view_default(&view);view.point=s->point;view.layer=s->layer;for(i=0;i<64;i++)key_geometry_draw(p,&s->work.geo.data,&view,0,i);}
 if(s->scene==9)for(i=0;i<256;i++){int16_t top=(int16_t)(127-((uint32_t)s->work.ntt.c[i]*127)/3328);plot_line(p,(int16_t)i,127,(int16_t)i,top,(uint8_t)(i==((s->wire[32]<<8)|s->wire[33])?1:i==((s->wire[34]<<8)|s->wire[35])?2:4));}
}
