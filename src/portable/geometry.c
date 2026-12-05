#include "geometry.h"
static const int16_t sine[65]={0,402,804,1205,1606,2006,2404,2801,3196,3590,3981,4370,4756,5139,5520,5897,6270,6639,7005,7366,7723,8076,8423,8765,9102,9434,9760,10080,10394,10702,11003,11297,11585,11866,12140,12406,12665,12916,13160,13395,13623,13842,14053,14256,14449,14635,14811,14978,15137,15286,15426,15557,15679,15791,15893,15986,16069,16143,16207,16261,16305,16340,16364,16379,16384};
static const int16_t axes_rom[7][2][8]={
{{13526,-9246,0,0,0,0,0,0},{9246,13526,0,0,0,0,0,0}},
{{11184,-7645,-9214,0,0,0,0,0},{10189,12700,1830,0,0,0,0,0}},
{{9542,-6522,-7861,8548,0,0,0,0},{11738,9253,-688,-6675,0,0,0,0}},
{{9019,-6165,-7430,8079,5348,0,0,0},{11871,7273,-1779,-4676,-7042,0,0,0}},
{{7811,-5339,-6435,6997,4632,-8191,0,0},{10418,7804,-822,-5518,-7481,-3451,0,0}},
{{7720,-5277,-6360,6916,4578,-8096,-2492,0},{9863,6633,-1171,-4473,-6391,-3645,7187,0}},
{{6812,-4656,-5612,6102,4040,-7143,-2199,7710},{6496,6951,571,-5515,-6572,-1108,6735,7577}}
};
int32_t geo_round(int32_t v,int32_t d) { return v<0 ? -((-v+d/2)/d) : (v+d/2)/d; }
int16_t geo_sin(uint16_t a)
{
    uint16_t q; a&=255; q=a&63;
    if(a&64) q=(uint16_t)(64-q);
    return (int16_t)((a&128) ? -sine[q] : sine[q]);
}
void geo_axes(uint16_t dim,int16_t axes[2][8])
{ uint16_t i,j; for(i=0;i<2;i++) for(j=0;j<8;j++) axes[i][j]=axes_rom[dim-2][i][j]; }
void geo_rotate(const int16_t *in,int16_t *out,uint16_t dim,uint16_t a,uint16_t b,uint16_t angle)
{
    uint16_t i; int32_t c=geo_sin((uint16_t)(angle+64)),s=geo_sin(angle),x=in[a],y=in[b];
    for(i=0;i<dim;i++) out[i]=in[i];
    out[a]=(int16_t)geo_round(x*c-y*s,16384);
    out[b]=(int16_t)geo_round(x*s+y*c,16384);
}
void geo_project(const int16_t *in,uint16_t dim,const int16_t axes[2][8],uint16_t scale,int16_t out[2])
{
    uint16_t i,j; int32_t acc;
    for(i=0;i<2;i++) {
        acc=0;for(j=0;j<dim;j++) acc+=(int32_t)in[j]*axes[i][j];
        /* First round Q22 to Q8, then convert to integer screen pixels. */
        acc=geo_round(geo_round(acc,16384)*(int32_t)scale,256);
        out[i]=(int16_t)(i ? 64-acc : 128+acc);
    }
}
void geo_mesh(Mesh *m,uint16_t kind)
{
    uint16_t i,j,k,n=0,a,b; m->edges=0;
    for(i=0;i<64;i++) for(j=0;j<8;j++) m->vertex[i][j]=0;
    if(kind==0) {
        m->dim=3;m->vertices=27;
        for(i=0;i<27;i++) {
            k=i;
            for(j=0;j<3;j++) {
                m->vertex[i][j]=(int16_t)(((int16_t)(k%3)-1)*512);k/=3;
            }
        }
        for(i=0;i<27;i++) for(j=0,k=1;j<3;j++,k=(uint16_t)(k*3)) if((i/k)%3<2) {
            m->edge[n][0]=(uint8_t)i;m->edge[n++][1]=(uint8_t)(i+k);
        }
    } else if(kind==3) {
        m->dim=6;m->vertices=12;
        for(i=0;i<12;i++) m->vertex[i][i/2]=(int16_t)((i&1) ? 768 : -768);
        for(a=0;a<12;a++) for(b=(uint16_t)(a+1);b<12;b++) if(a/2!=b/2) {
            m->edge[n][0]=(uint8_t)a;m->edge[n++][1]=(uint8_t)b;
        }
    } else {
        m->dim=(uint16_t)(kind==1 ? 4 : 6);m->vertices=(uint16_t)(1u<<m->dim);
        for(i=0;i<m->vertices;i++) for(j=0;j<m->dim;j++) m->vertex[i][j]=(int16_t)((i&(1u<<j)) ? 512 : -512);
        for(i=0;i<m->vertices;i++) for(j=0;j<m->dim;j++) if(!(i&(1u<<j))) {
            m->edge[n][0]=(uint8_t)i;m->edge[n++][1]=(uint8_t)(i|(1u<<j));
        }
    }
    m->edges=n;
}
void geo_plane(uint16_t dim,uint16_t plane,uint16_t *a,uint16_t *b)
{
    uint16_t i,j,n=0; plane=(uint16_t)(plane%(dim*(dim-1)/2));
    for(i=0;i<dim;i++) for(j=(uint16_t)(i+1);j<dim;j++) if(n++==plane) { *a=i;*b=j;return; }
}
void geo_cache(const Mesh *m,Projection *p,uint16_t angle,uint16_t plane,uint16_t scale)
{
    int16_t axes[2][8],rot[8];uint16_t a=0,b=1,i;
    geo_axes(m->dim,axes);geo_plane(m->dim,plane,&a,&b);
    for(i=0;i<m->vertices;i++) {
        geo_rotate(m->vertex[i],rot,m->dim,a,b,angle);
        geo_project(rot,m->dim,(const int16_t (*)[8])axes,scale,p->xy[i]);
    }
}
void lattice_init(Lattice *l,uint16_t triangular)
{
    l->basis[0][0]=20;l->basis[0][1]=0;
    l->basis[1][0]=(int16_t)(triangular ? 10 : 0);l->basis[1][1]=(int16_t)(triangular ? 17 : 20);
    l->i=1;l->j=1;l->zoom=1;l->equivalent=0;l->triangular=triangular;
}
void lattice_change(Lattice *l,uint16_t equivalent)
{
    if(equivalent==l->equivalent) return;
    l->i=(int16_t)(l->i+(equivalent ? -l->j : l->j)); l->equivalent=equivalent;
}
void lattice_world(const Lattice *l,int16_t out[2])
{
    uint16_t k;for(k=0;k<2;k++) out[k]=(int16_t)((int32_t)l->i*l->basis[0][k]+(int32_t)l->j*(l->basis[1][k]+l->equivalent*l->basis[0][k]));
}
void lattice_segment(const Lattice *l,uint16_t id,int16_t out[4],uint8_t *color)
{
    int32_t a[2],b[2],x0=0,y0=0,x1=0,y1=0;int16_t point[2];uint16_t k;
    for(k=0;k<2;k++) { a[k]=l->basis[0][k];b[k]=l->basis[1][k]+(int32_t)l->equivalent*a[k]; }
    *color=1;
    if(id<22) {
        int32_t t=(int32_t)(id%11)-5;
        if(id<11) { x0=-5*a[0]+t*b[0];y0=-5*a[1]+t*b[1];x1=5*a[0]+t*b[0];y1=5*a[1]+t*b[1]; }
        else { x0=t*a[0]-5*b[0];y0=t*a[1]-5*b[1];x1=t*a[0]+5*b[0];y1=t*a[1]+5*b[1]; }
    } else if(id<26) {
        *color=3;
        switch(id-22) {
        case 0:x1=a[0];y1=a[1];break;
        case 1:x0=a[0];y0=a[1];x1=a[0]+b[0];y1=a[1]+b[1];break;
        case 2:x0=a[0]+b[0];y0=a[1]+b[1];x1=b[0];y1=b[1];break;
        default:x0=b[0];y0=b[1];break;
        }
    } else if(id<32) {
        k=(uint16_t)((id-26)/3);*color=(uint8_t)(1+k);
        x1=k ? b[0] : a[0];y1=k ? b[1] : a[1];
        if(id%3!=2) { x0=x1-3;y0=y1+(id%3==0 ? 3 : -3); }
    } else {
        lattice_world(l,point);*color=3;x0=x1=point[0];y0=y1=point[1];
        if(id==32) { x0-=3;x1+=3; } else { y0-=3;y1+=3; }
    }
    out[0]=(int16_t)(128+x0*l->zoom);out[1]=(int16_t)(64-y0*l->zoom);
    out[2]=(int16_t)(128+x1*l->zoom);out[3]=(int16_t)(64-y1*l->zoom);
    /* Only the inspected cross can exceed the raster contract. It is wholly
     * off-screen there; saturating preserves rejection and bounds products. */
    for(k=0;k<4;k++) { if(out[k]<-2048) out[k]=-2048;if(out[k]>2048) out[k]=2048; }
}
