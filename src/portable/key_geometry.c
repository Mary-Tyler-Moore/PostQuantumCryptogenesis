#include "key_geometry.h"
void key_geometry_derive(KeyGeometry *out,const uint8_t d[32],const uint8_t ek[800],Sponge *s,NttPolynomial *tmp,uint8_t seeds[64])
{
    uint16_t j,i;const uint8_t k=2;
    sponge_init(s,1,SPONGE_BACKEND);(void)sponge_absorb(s,d,32);(void)sponge_absorb(s,&k,1);sponge_squeeze(s,seeds,64);
    for(j=0;j<2;j++) {
        sample_noise(&out->layer[0].p[j],seeds+32,(uint8_t)j,3,s);
        sample_noise(&out->layer[1].p[j],seeds+32,(uint8_t)(j+2),3,s);
        for(i=0;i<128;i++) {
            const uint8_t *b=ek+384*j+3*i;
            tmp->c[2*i]=(uint16_t)(b[0]+((uint16_t)(b[1]&15u)<<8));
            tmp->c[2*i+1]=(uint16_t)((b[1]>>4)+((uint16_t)b[2]<<4));
        }
        ntt_inverse(&out->layer[2].p[j],tmp);
    }
    lab_clear(s,sizeof(*s));lab_clear(tmp,sizeof(*tmp));lab_clear(seeds,64);
}
void key_view_default(KeyView *v)
{
    uint16_t i;v->mode=0;v->layer=0;v->point=0;v->zoom=2;v->normalize=0;v->independent=0;v->component=0;
    for(i=0;i<3;i++) v->angle[i]=0;
}
int16_t key_source(const KeyGeometry *g,uint16_t l,uint16_t c,uint16_t i) { return poly_centered(g->layer[l].p[c].c[i]); }
int16_t key_shifted(const PolyVector *v,uint16_t c,uint16_t i,uint16_t shift)
{
    uint16_t s=(uint16_t)(shift&255u),j=(uint16_t)((i+256u-s)&255u);
    int16_t x=poly_centered(v->p[c].c[j]);
    return (int16_t)(((i<s) ^ ((shift>>8)&1u)) ? -x : x);
}
void key_group_sum(const KeyGeometry *g,uint16_t l,uint16_t point,int32_t out[2])
{
    uint16_t k,c=(uint16_t)(point/32),start=(uint16_t)((point%32)*8);out[0]=0;out[1]=0;
    for(k=0;k<8;k++) { int32_t x=key_source(g,l,c,(uint16_t)(start+k));out[k&1u]+=(k&2u) ? -x : x; }
}
void key_orbit_sum(const KeyGeometry *g,uint16_t l,uint16_t component,uint16_t dim,uint16_t shift,int32_t out[2])
{
    uint16_t i,c,n=(uint16_t)(dim/256);out[0]=0;out[1]=0;
    for(c=0;c<n;c++) for(i=0;i<256;i+=32) {
        int32_t x=key_shifted(&g->layer[l],(uint16_t)(n==1 ? component : c),i,shift);
        uint16_t global=(uint16_t)(256*c+i);out[(i/32)&1u]+=((global/64)&1u) ? -x : x;
    }
}
void key_screen(const int32_t sum[2],const KeyView *v,uint16_t l,int16_t out[2])
{
    uint16_t angle=v->angle[v->independent ? l : 0];int32_t c=geo_sin((uint16_t)(angle+64)),s=geo_sin(angle),x,y;
    int32_t divisor=(int32_t)(128u>>v->zoom),multiply=1;
    if(v->normalize) { if(l<2) { divisor=1;multiply=16; }else divisor=32; }
    x=geo_round(sum[0]*c-sum[1]*s,16384);y=geo_round(sum[0]*s+sum[1]*c,16384);
    out[0]=(int16_t)(128+geo_round(x*multiply,divisor));out[1]=(int16_t)(64-geo_round(y*multiply,divisor));
}
static void marker(Plot *p,int16_t x,int16_t y,uint16_t layer,uint8_t color)
{
    if(layer==0) { plot_line(p,(int16_t)(x-1),y,(int16_t)(x+1),y,color);plot_line(p,x,(int16_t)(y-1),x,(int16_t)(y+1),color); }
    else if(layer==1) { plot_point(p,(int16_t)(x-1),(int16_t)(y-1),color);plot_point(p,x,y,color);plot_point(p,(int16_t)(x+1),(int16_t)(y+1),color);plot_point(p,(int16_t)(x-1),(int16_t)(y+1),color);plot_point(p,(int16_t)(x+1),(int16_t)(y-1),color); }
    else { plot_line(p,(int16_t)(x-1),(int16_t)(y-1),(int16_t)(x+1),(int16_t)(y-1),color);plot_line(p,(int16_t)(x-1),(int16_t)(y+1),(int16_t)(x+1),(int16_t)(y+1),color);plot_point(p,(int16_t)(x-1),y,color);plot_point(p,(int16_t)(x+1),y,color); }
}
void key_orbit_cache(Projection *cache,const KeyGeometry *g,const KeyView *v)
{
    uint16_t i;int32_t sum[2];
    for(i=0;i<32;i++) {
        key_orbit_sum(g,v->layer,v->component,(uint16_t)(v->mode==2 ? 256 : 512),(uint16_t)(16*i),sum);
        key_screen(sum,v,v->layer,cache->xy[i]);
    }
}
void key_orbit_draw(Plot *p,const Projection *cache,const KeyView *v,uint16_t sample)
{
    static const uint8_t colors[3]={1,4,2};int16_t x,y;
    if(sample==0) { plot_line(p,0,64,255,64,3);plot_line(p,128,0,128,127,3); }
    if(sample>=32) return;
    x=cache->xy[sample][0];y=cache->xy[sample][1];
    marker(p,x,y,v->layer,colors[v->layer]);
    if(sample==(v->point&31u)) { plot_line(p,(int16_t)(x-3),(int16_t)(y-3),(int16_t)(x+3),(int16_t)(y-3),3);plot_line(p,(int16_t)(x-3),(int16_t)(y+3),(int16_t)(x+3),(int16_t)(y+3),3); }
}
void key_geometry_draw(Plot *p,const KeyGeometry *g,const KeyView *v,const uint8_t fp[8],uint16_t sample)
{
    static const uint8_t colors[3]={1,4,2};uint16_t l;int32_t sum[2];int16_t xy[2];
    if(sample==0) { plot_line(p,0,64,255,64,3);plot_line(p,128,0,128,127,3);if(v->mode==1) { plot_line(p,42,0,42,127,3);plot_line(p,214,0,214,127,3); } }
    if(v->mode==5) {
        if(sample<64) { uint16_t bit=(uint16_t)((fp[sample/8]>>(7-sample%8))&1u);plot_line(p,(int16_t)(sample*4),110,(int16_t)(sample*4),(int16_t)(bit ? 20 : 95),2); }
        return;
    }
    if(v->mode==4) {
        int16_t a=(int16_t)sample,value=key_source(g,v->layer,v->component,sample);int32_t radius;
        /* Signed radial encoding, common coefficient bound. Zero radius=32.
         * It is an encoding, not a projection or magnitude-preserving plot. */
        radius=32+geo_round((int32_t)value*24,1664);
        xy[0]=(int16_t)(128+geo_round(radius*geo_sin((uint16_t)(a+64)),16384));xy[1]=(int16_t)(64-geo_round(radius*geo_sin((uint16_t)a),16384));
        plot_line(p,128,64,xy[0],xy[1],colors[v->layer]);return;
    }
    if(v->mode>=2 && sample>=32) return;
    for(l=0;l<3;l++) {
        if(v->mode>=2 && l!=v->layer) continue;
        if(v->mode<2) key_group_sum(g,l,sample,sum);
        else key_orbit_sum(g,l,v->component,(uint16_t)(v->mode==2 ? 256 : 512),(uint16_t)(sample*16),sum);
        key_screen(sum,v,l,xy);
        if(v->mode==1) {
            /* Three crops of one coordinate system, identical units/pixel.
             * Discard outside panel instead of rescaling one layer. */
            int16_t x=(int16_t)(xy[0]-128);if(x<-39 || x>39) continue;
            xy[0]=(int16_t)(42+86*l+x);
        }
        marker(p,xy[0],xy[1],l,colors[l]);
        if(l==v->layer && sample==(v->mode>=2 ? (v->point&31u) : v->point)) { plot_line(p,(int16_t)(xy[0]-3),(int16_t)(xy[1]-3),(int16_t)(xy[0]+3),(int16_t)(xy[1]-3),3);plot_line(p,(int16_t)(xy[0]-3),(int16_t)(xy[1]+3),(int16_t)(xy[0]+3),(int16_t)(xy[1]+3),3); }
    }
}
