#include "m04_display.h"
void noise_histogram(NoiseHistogram *h,const Polynomial *p,uint16_t eta)
{
    static const uint16_t theory2[7]={0,16,64,96,64,16,0},theory3[7]={4,24,60,80,60,24,4};
    uint16_t i;int32_t sum=0,squares=0;
    for(i=0;i<7;i++) { h->observed[i]=0;h->theory[i]=eta==2 ? theory2[i] : theory3[i]; }
    for(i=0;i<256;i++) { int16_t v=poly_centered(p->c[i]);h->observed[v+3]++;sum+=v;squares+=(int32_t)v*v; }
    h->mean1000=(int16_t)((sum*1000)/256);h->variance1000=(uint16_t)(((squares*256-sum*sum)*1000)/65536);
}
void noise_draw(Plot *p,const NoiseHistogram *h,uint16_t bin)
{
    int16_t x,y,end,center=(int16_t)(24+34*bin);
    if(bin>=7) return;
    end=(int16_t)(120-((uint32_t)h->observed[bin]*112)/128);
    for(x=(int16_t)(center-14);x<center-2;x++) for(y=end;y<120;y++) plot_point(p,x,y,1);
    end=(int16_t)(120-((uint32_t)h->theory[bin]*112)/128);
    for(x=(int16_t)(center+2);x<center+14;x++) for(y=end;y<120;y++) plot_point(p,x,y,2);
    plot_line(p,4,120,251,120,3);
}
void ntt_draw(Plot *p,const NttPolynomial *n,const Butterfly *b,uint16_t column)
{
    int16_t top=(int16_t)(127-((uint32_t)n->c[column]*127)/3328);
    plot_line(p,(int16_t)column,127,(int16_t)column,top,1);
    if(column==b->first || column==b->second) plot_line(p,(int16_t)column,0,(int16_t)column,127,3);
}
