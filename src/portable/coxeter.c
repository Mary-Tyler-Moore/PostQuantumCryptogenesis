#include "coxeter.h"
#include "polynomial.h"
#include "coxeter_tables.h"
uint16_t cox_count(uint16_t o) { static const uint16_t n[5]={64,72,72,48,240};return n[o]; }
uint16_t cox_order(uint16_t o) { return (uint16_t)(o==4 ? 30 : 12); }
uint16_t cox_dimension(uint16_t o) { return (uint16_t)(o==3 ? 4 : o==4 ? 8 : 6); }
void cox_vertex(uint16_t o,uint16_t index,int16_t out[8])
{
    uint16_t i,j,code,n=0,dim=cox_dimension(o);for(i=0;i<8;i++) out[i]=0;
    if(o==0) { for(i=0;i<6;i++) out[i]=(int16_t)((index&(1u<<i)) ? 1 : -1);return; }
    if(o==2) { for(i=0;i<6;i++) out[i]=(int16_t)(e6_positive[index%36][i]*(index<36 ? 1 : -1));return; }
    if(o==1 || o==3) {
        if(index<2*dim) { out[index/2]=(int16_t)((index&1u) ? 2 : -2);return; }
        index=(uint16_t)(index-2*dim);
        if(o==3) { if(index<16) { for(i=0;i<4;i++) out[i]=(int16_t)((index&(1u<<(3-i))) ? 1 : -1);return; }index=(uint16_t)(index-16); }
    }
    if(o==4 && index>=112) {
        index=(uint16_t)(index-112);
        for(code=0;code<256;code++) {
            uint16_t parity=0;for(i=0;i<8;i++) parity^=(uint16_t)((code>>i)&1u);
            if(!parity) { if(n++==index) { for(i=0;i<8;i++) out[i]=(int16_t)((code&(1u<<(7-i))) ? 1 : -1);return; } }
        }return;
    }
    /* Pair roots: index /4 chooses lexicographic coordinate pair; bits signs. */
    code=(uint16_t)(index&3u);index=(uint16_t)(index/4);
    for(i=0;i<dim;i++) for(j=(uint16_t)(i+1);j<dim;j++) if(n++==index) { out[i]=(int16_t)((code&2u) ? 2 : -2);out[j]=(int16_t)((code&1u) ? 2 : -2);return; }
}
void cox_action(uint16_t o,uint16_t step,const int16_t in[8],int16_t out[8])
{
    uint16_t i,j,d=cox_dimension(o);const int8_t *matrix;int16_t divisor=1;
    step=(uint16_t)(step%cox_order(o));
    if(o==0 || o==1) matrix=&b6_actions[step][0][0];
    else if(o==2) matrix=&e6_actions[step][0][0];
    else if(o==3) { matrix=&f4_actions[step][0][0];divisor=4; }
    else { matrix=&e8_actions[step][0][0];divisor=4; }
    for(i=0;i<8;i++) { int16_t sum=0;if(i<d) for(j=0;j<d;j++) sum=(int16_t)(sum+matrix[i*d+j]*in[j]);out[i]=(int16_t)(sum/divisor); }
}
void cox_project(uint16_t o,const int16_t point[8],uint16_t scale,int16_t out[2])
{
    const int16_t *axes;uint16_t a,j,d=cox_dimension(o);int32_t divisor=(int32_t)(o==2 ? 16384 : 32768);
    if(o==0 || o==1) axes=&b6_axes[0][0];else if(o==2) axes=&e6_axes[0][0];else if(o==3) axes=&f4_axes[0][0];else axes=&e8_axes[0][0];
    for(a=0;a<2;a++) { int32_t sum=0;for(j=0;j<d;j++) sum+=(int32_t)point[j]*axes[a*d+j];sum=geo_round(sum*(int32_t)scale,divisor);out[a]=(int16_t)(a ? 64-sum : 128+sum); }
}
static int16_t quadratic_sign(int32_t a,int32_t b)
{
    if(!a) return (int16_t)((b>0)-(b<0));
    if(!b || (a>0)==(b>0)) return (int16_t)((a>0)-(a<0));
    return (int16_t)(a*a>3*b*b ? (a>0)-(a<0) : (b>0)-(b<0));
}
uint16_t cox_window(const int16_t q2[8])
{
    uint16_t f,j,boundary=0;
    for(f=0;f<20;f++) {
        int32_t a=0,b=0,sa=b6_facets[f][6][0],sb=b6_facets[f][6][1];int16_t lo,hi;
        for(j=0;j<6;j++) { a+=(int32_t)b6_facets[f][j][0]*q2[j];b+=(int32_t)b6_facets[f][j][1]*q2[j]; }
        lo=quadratic_sign(sa-a,sb-b);hi=quadratic_sign(sa+a,sb+b);
        if(lo<0 || hi<0) return 0;
        if(!lo || !hi) boundary=1;
    }return (uint16_t)(boundary ? 2 : 1);
}
uint16_t cox_window_adjust(const int16_t q2[8],int16_t shift,uint16_t size){
 uint16_t f,j;
 /* Facet normals lie in perpendicular space, so dot(n,P_perp(e1))=n[0].
  * Multiply the original exact quadratic-field test by8. With q2=2q,
  * center shift/4 in physical coordinates subtracts4*shift*n[0].
  * For the fixed729 candidates and documented controls, |a|,|b|<512;
  * all exact sign-test squares and 3*b*b fit int32. */
 for(f=0;f<20;f++){
  int32_t a=0,b=0,sa=(int32_t)size*b6_facets[f][6][0],sb=(int32_t)size*b6_facets[f][6][1];
  for(j=0;j<6;j++){a+=(int32_t)b6_facets[f][j][0]*q2[j];b+=(int32_t)b6_facets[f][j][1]*q2[j];}
  a=8*a-4*(int32_t)shift*b6_facets[f][0][0];b=8*b-4*(int32_t)shift*b6_facets[f][0][1];
  if(quadratic_sign(sa-a,sb-b)<0||quadratic_sign(sa+a,sb+b)<0)return 0;
 }return 1;
}
void cox_candidate(uint16_t index,int16_t q2[8])
{
    int16_t i;for(i=5;i>=0;i--) { q2[i]=(int16_t)(((int16_t)(index%3)-1)*2);index=(uint16_t)(index/3); }q2[6]=0;q2[7]=0;
}
uint16_t toy_b(const ToyLwe *v,uint16_t sample,uint16_t noisy)
{
    uint16_t a=(uint16_t)((v->a+sample)%v->q);return lab_reduce((int16_t)(a*v->s+(noisy ? v->e : 0)),v->q);
}
uint32_t toy_candidates(const ToyLwe *v)
{
    uint16_t s,j;uint32_t mask=0;int16_t bound=(int16_t)(v->e<0 ? -v->e : v->e);
    for(s=0;s<v->q;s++) {
        uint16_t fit=1;for(j=0;j<2;j++) { int16_t r=(int16_t)lab_reduce((int16_t)(toy_b(v,j,1)-((v->a+j)%v->q)*s),v->q);if(r>(int16_t)(v->q/2)) r=(int16_t)(r-v->q);if(r>bound || r<-bound) fit=0; }
        if(fit) mask|=(uint32_t)1u<<s;
    }return mask;
}
uint16_t toy_nearest(int16_t x,int16_t y,uint16_t eq,int16_t out[4])
{
    int16_t i,j;uint16_t best=65535;
    for(i=-4;i<=4;i++) for(j=-4;j<=4;j++) {
        int16_t px=(int16_t)(20*i+(6+20*eq)*j),py=(int16_t)(18*j);int32_t dx=(int32_t)x-px,dy=(int32_t)y-py;uint32_t d=(uint32_t)(dx*dx+dy*dy);
        if(d<best) { best=(uint16_t)d;out[0]=i;out[1]=j;out[2]=px;out[3]=py; }
    }return best;
}
