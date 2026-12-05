#include "inspector.h"
#include "geometry.h"
void inspector_column(Plot *p,const Polynomial *a,const InspectorPose *s,uint16_t i)
{
    uint16_t x,y;uint16_t v=a->c[i];uint8_t color;
    if(s->heatmap) {
        uint16_t left=(uint16_t)((i&15u)*16u),top=(uint16_t)((i>>4)*8u);
        color=(uint8_t)(4u+((uint32_t)v*11u)/POLY_Q);
        for(y=0;y<8;y++) for(x=0;x<16;x++) {
            uint8_t c=(uint8_t)((x==0 || y==0) ? 0 : color);
            if(i==s->index && (x==0 || x==15 || y==0 || y==7)) c=3;
            plot_point(p,(int16_t)(left+x),(int16_t)(top+y),c);
        }
    } else {
        int16_t value=poly_centered(v),base=(int16_t)(s->canonical ? 127 : 64);
        int16_t end=s->canonical ? (int16_t)(127-((uint32_t)v*127u)/3328u) : (int16_t)(64-((int32_t)value*63)/1664);
        color=(uint8_t)(value<0 ? 2 : 1);
        plot_point(p,(int16_t)i,base,2);
        plot_line(p,(int16_t)i,base,(int16_t)i,end,color);
        if(i==s->index) plot_line(p,(int16_t)i,0,(int16_t)i,127,3);
    }
}
static void circle_point(uint16_t k,uint16_t m,int16_t *x,int16_t *y)
{
    uint16_t a=(uint16_t)(((uint32_t)k*256u)/m);
    *x=(int16_t)(128+((int32_t)geo_sin((uint16_t)(a+64))*54)/16384);
    *y=(int16_t)(64-((int32_t)geo_sin(a)*54)/16384);
}
void lab_draw(Plot *p,const InspectorPose *s,uint16_t item)
{
    uint16_t m=s->modulus,r=lab_reduce(s->operand,m);int16_t x,y,x1,y1;
    if(s->mode==1) {
        if(item>=m) return;
        circle_point(item,m,&x,&y);circle_point((uint16_t)(((uint32_t)item*s->factor)%m),m,&x1,&y1);
        plot_line(p,x,y,x1,y1,1);plot_point(p,x,y,3);plot_point(p,(int16_t)(x+1),y,3);
    } else if(s->mode==2) {
        uint16_t value;
        if(item>15) return;
        value=lab_power(r,item,m);x=(int16_t)(8+item*15);y=(int16_t)(116-((uint32_t)value*100u)/(m-1));
        plot_line(p,x,116,x,y,(uint8_t)(item==s->exponent ? 3 : 1));
        plot_line(p,8,116,248,116,2);
    } else {
        int16_t inv=lab_inverse(r,m);
        if(item>=m) return;
        x=(int16_t)(8+((uint32_t)item*240u)/(m-1));
        plot_line(p,x,60,x,68,(uint8_t)(item==r ? 3 : 1));
        if(item==0) plot_line(p,8,64,248,64,1);
        if(s->mode==3 && inv>=0 && item==r) {
            x1=(int16_t)(8+((uint32_t)(uint16_t)inv*240u)/(m-1));
            plot_line(p,x,60,128,12,2);plot_line(p,128,12,x1,60,2);
        }
    }
}
