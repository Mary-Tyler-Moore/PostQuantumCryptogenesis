#include "ntt.h"
#include "ntt_tables.h"
static void butterfly_values(uint16_t *a,uint16_t *b,uint16_t z,uint16_t inverse)
{
    uint16_t u=*a,v=*b;
    if(!inverse) { uint16_t t=poly_mul_mod(z,v);*a=poly_add_mod(u,t);*b=poly_sub_mod(u,t); }
    else { *a=poly_add_mod(u,v);*b=poly_mul_mod(z,poly_sub_mod(u,v)); }
}
void ntt_stage(NttPolynomial *p,uint16_t stage,uint16_t inverse)
{
    uint16_t len=(uint16_t)(inverse ? 2u<<stage : 128u>>stage),group=0,start,j;
    uint16_t base=(uint16_t)(128u/len);
    for(start=0;start<256;start=(uint16_t)(start+2*len),group++) {
        uint16_t z=inverse ? ntt_inverse_zeta[base+group] : ntt_zeta[base+group];
        for(j=start;j<start+len;j++) butterfly_values(&p->c[j],&p->c[j+len],z,inverse);
    }
    if(inverse && stage==6) for(j=0;j<256;j++) p->c[j]=poly_mul_mod(p->c[j],3303);
}
void ntt_forward(NttPolynomial *out,const Polynomial *in)
{ uint16_t i;for(i=0;i<256;i++) out->c[i]=in->c[i];for(i=0;i<7;i++) ntt_stage(out,i,0); }
void ntt_inverse(Polynomial *out,NttPolynomial *work)
{ uint16_t i;for(i=0;i<7;i++) ntt_stage(work,i,1);for(i=0;i<256;i++) out->c[i]=work->c[i]; }
void ntt_inspect(NttPolynomial *p,uint16_t stage,uint16_t inverse,uint16_t ordinal,Butterfly *out)
{
    uint16_t len=(uint16_t)(inverse ? 2u<<stage : 128u>>stage),group=(uint16_t)(ordinal/len);
    out->first=(uint16_t)(2*len*group+ordinal%len);out->second=(uint16_t)(out->first+len);
    out->twiddle=inverse ? ntt_inverse_zeta[128/len+group] : ntt_zeta[128/len+group];
    out->in0=p->c[out->first];out->in1=p->c[out->second];
    ntt_stage(p,stage,inverse);out->out0=p->c[out->first];out->out1=p->c[out->second];
}
void ntt_base_product(NttPolynomial *out,const NttPolynomial *a,const NttPolynomial *b)
{
    uint16_t i;
    for(i=0;i<128;i++) {
        uint16_t z=ntt_zeta[64+i/2],a0=a->c[2*i],a1=a->c[2*i+1],b0=b->c[2*i],b1=b->c[2*i+1];
        if(i&1u) z=poly_sub_mod(0,z);
        out->c[2*i]=poly_add_mod(poly_mul_mod(a0,b0),poly_mul_mod(z,poly_mul_mod(a1,b1)));
        out->c[2*i+1]=poly_add_mod(poly_mul_mod(a0,b1),poly_mul_mod(a1,b0));
    }
}
void ntt_product(Polynomial *out,const Polynomial *a,const Polynomial *b,NttWorkspace *ws)
{
    ntt_forward(&ws->a,a);ntt_forward(&ws->b,b);ntt_base_product(&ws->a,&ws->a,&ws->b);ntt_inverse(out,&ws->a);
}
