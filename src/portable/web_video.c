#include "web_video.h"
#include "coxeter.h"
static int16_t signed16(const uint8_t *p){uint16_t n=(uint16_t)(((uint16_t)p[0]<<8)|p[1]);return (int16_t)(n<=32767u?(int32_t)n:(int32_t)n-65536);}
void n10_video_begin(N10Video *v,const N10Http *s){
 uint16_t i,j,at;v->scene=s->video_scene;v->revision=s->video_revision;v->visible=s->video_edges;v->selected=255;v->work=0;v->phase=0;
 if(v->scene==6){v->pattern=&s->store.g.pattern;v->points=s->store.g.pattern.points;v->edges=s->store.g.pattern.edges;v->visible=s->store.g.pattern.departures_visible;return;}
 if(v->scene==0){
  v->points=16;v->edges=32;v->angle=s->store.g.geometry.angle;v->plane=s->store.g.geometry.plane;
  for(i=0;i<16;i++)for(j=0;j<2;j++)v->xy[i][j]=s->store.g.geometry.projection.xy[i][j];
  for(i=0;i<32;i++)for(j=0;j<2;j++)v->edge[i][j]=s->store.g.geometry.mesh.edge[i][j];
 }else{
  v->points=s->store.g.gallery.points;v->edges=s->store.g.gallery.edges;
  v->angle=v->scene>=4?s->store.g.gallery.angle[v->scene-4]:s->store.g.gallery.step;
  v->plane=v->scene>=4?s->store.g.gallery.plane[v->scene-4]:0;
  for(i=0;i<v->points;i++)for(j=0;j<2;j++)v->xy[i][j]=signed16(s->store.g.gallery.wire+16+i*4+j*2);
  at=(uint16_t)(16+v->points*4);
  for(i=0;i<v->edges;i++)for(j=0;j<2;j++)v->edge[i][j]=v->scene>=4?s->store.g.gallery.mesh.edge[i][j]:s->store.g.gallery.wire[at+i*2+j];
  if(v->scene==1){int16_t q[8],r[8];v->selected=0;
   /* Same signed permutation and bit-to-ID rule as the returned header. */
   cox_vertex(0,0,q);cox_action(0,s->store.g.gallery.step,q,r);for(i=0;i<6;i++)if(r[i]>0)v->selected=(uint16_t)(v->selected|(1u<<i));
  }
 }
}
static int16_t x(const N10Video *v,uint16_t i){return v->scene==0?(int16_t)(128+(v->xy[i][0]-128)*4):v->xy[i][0];}
static int16_t y(const N10Video *v,uint16_t i){return v->scene==0?(int16_t)(64+(v->xy[i][1]-64)*4):v->xy[i][1];}
static int pattern_step(N10Video *v,Plot *surface){
 const N10Pattern *p=v->pattern;uint16_t i,end,at;
 if(v->phase==0){end=(uint16_t)(v->work+64);for(i=v->work;i<end;i++)plot_tile(&v->drawing,i,0);v->work=end;if(end==512){v->phase=1;v->work=0;}return 0;}
 if(v->phase==1){
  end=(uint16_t)(v->work+16);if(end>p->edges)end=p->edges;at=(uint16_t)(32+p->points*8);
  for(i=v->work;i<end;i++){uint16_t a=(uint16_t)(32+p->wire[at+2*i]*8),b=(uint16_t)(32+p->wire[at+2*i+1]*8);plot_line(&v->drawing,signed16(p->wire+a+2),signed16(p->wire+a+4),signed16(p->wire+b+2),signed16(p->wire+b+4),4);}
  v->work=end;if(end==p->edges){v->phase=2;v->work=0;}return 0;
 }
 if(v->phase==2){
  end=(uint16_t)(v->work+24);if(end>p->points)end=p->points;
  for(i=v->work;i<end;i++){int16_t a,b;uint8_t c;at=(uint16_t)(32+i*8);a=signed16(p->wire+at+2);b=signed16(p->wire+at+4);c=p->wire[at+6];plot_point(&v->drawing,a,b,c);plot_point(&v->drawing,(int16_t)(a+1),b,c);plot_point(&v->drawing,a,(int16_t)(b+1),c);}
  v->work=end;if(end==p->points){v->phase=3;v->work=0;}return 0;
 }
 if(v->phase==3){
  uint16_t count=v->visible?p->departures:0;end=(uint16_t)(v->work+8);if(end>count)end=count;at=(uint16_t)(32+p->points*8+p->edges*2);
  for(i=v->work;i<end;i++){int16_t a=signed16(p->wire+at+i*6+2),b=signed16(p->wire+at+i*6+4);plot_line(&v->drawing,(int16_t)(a-2),(int16_t)(b-2),(int16_t)(a+2),(int16_t)(b-2),2);plot_line(&v->drawing,(int16_t)(a-2),(int16_t)(b+2),(int16_t)(a+2),(int16_t)(b+2),2);plot_line(&v->drawing,(int16_t)(a-2),(int16_t)(b-2),(int16_t)(a-2),(int16_t)(b+2),2);plot_line(&v->drawing,(int16_t)(a+2),(int16_t)(b-2),(int16_t)(a+2),(int16_t)(b+2),2);}
  v->work=end;if(end==count){v->phase=4;v->work=0;}return 0;
 }
 if(v->phase==4){end=(uint16_t)(v->work+64);for(i=v->work;i<end;i++)plot_copy_tile(surface,&v->drawing,i);v->work=end;if(end==512){v->phase=5;return 1;}return 0;}
 return v->phase==5;
}
int n10_video_step(N10Video *v,Plot *surface){
 uint16_t i,j,end;
 if(v->scene==6)return pattern_step(v,surface);
 if(v->phase==0){
  end=(uint16_t)(v->work+128);for(i=v->work;i<end;i++)plot_tile(&v->drawing,i,0);
  v->work=end;if(end==512){v->work=0;v->phase=1;}return 0;
 }
 if(v->phase==1){
  end=(uint16_t)(v->work+32);if(end>v->edges)end=v->edges;
  if(v->scene!=2||v->visible)for(i=v->work;i<end;i++){
   uint16_t a=v->edge[i][0],b=v->edge[i][1];uint8_t color=1;
   if(v->scene==0)color=(uint8_t)((a^b)==8?3:(a&8)?2:1);
   else if(v->scene==1||v->scene==2)color=4;
   plot_line(&v->drawing,x(v,a),y(v,a),x(v,b),y(v,b),color);
  }
  v->work=end;if(end==v->edges){v->work=0;v->phase=2;}return 0;
 }
 if(v->phase==2){
  if(v->scene==1||v->scene==2)for(i=0;i<v->points;i++){
   plot_point(&v->drawing,x(v,i),y(v,i),1);
   if(v->scene==2){plot_point(&v->drawing,(int16_t)(x(v,i)+1),y(v,i),1);plot_point(&v->drawing,x(v,i),(int16_t)(y(v,i)+1),1);}
  }
  if(v->scene==1&&v->selected<v->points){int16_t a=x(v,v->selected),b=y(v,v->selected);
   plot_line(&v->drawing,(int16_t)(a-3),(int16_t)(b-3),(int16_t)(a+3),(int16_t)(b-3),2);
   plot_line(&v->drawing,(int16_t)(a-3),(int16_t)(b+3),(int16_t)(a+3),(int16_t)(b+3),2);
   plot_line(&v->drawing,(int16_t)(a-3),(int16_t)(b-3),(int16_t)(a-3),(int16_t)(b+3),2);
   plot_line(&v->drawing,(int16_t)(a+3),(int16_t)(b-3),(int16_t)(a+3),(int16_t)(b+3),2);
   plot_point(&v->drawing,a,b,3);
  }
  v->phase=3;return 0;
 }
 if(v->phase==3){
  end=(uint16_t)(v->work+128);for(j=v->work;j<end;j++)plot_copy_tile(surface,&v->drawing,j);
  v->work=end;if(end==512){v->phase=4;return 1;}
 }
 return v->phase==4;
}
