#include "polynomial.h"
#include "polynomial_fixture.h"
#include <stddef.h>
uint16_t poly_canonical(int32_t a)
{
    int32_t r=a%POLY_Q;return (uint16_t)(r<0 ? r+POLY_Q : r);
}
int16_t poly_centered(uint16_t a) { return (int16_t)(a>1664 ? (int32_t)a-POLY_Q : a); }
uint16_t poly_add_mod(uint16_t a,uint16_t b) { uint16_t r=(uint16_t)(a+b);return (uint16_t)(r>=POLY_Q ? r-POLY_Q : r); }
uint16_t poly_sub_mod(uint16_t a,uint16_t b) { return (uint16_t)(a>=b ? a-b : (uint16_t)(a+POLY_Q)-b); }
uint16_t poly_mul_mod(uint16_t a,uint16_t b) { return (uint16_t)(((uint32_t)a*b)%POLY_Q); }
void poly_add(Polynomial *out,const Polynomial *a,const Polynomial *b)
{
    uint16_t i;for(i=0;i<POLY_N;i++) out->c[i]=poly_add_mod(a->c[i],b->c[i]);
}
void poly_multiply(Polynomial *out,const Polynomial *a,const Polynomial *b,PolyWorkspace *ws)
{
    uint16_t k,i,j;
    /* x^256=-1: terms with i>k wrap and subtract. Reduce every 16 terms.
     * |acc| <= 3328 + 16*3328^2 =177212672 < INT32_MAX.
     * Product widened BEFORE multiply. Signed remainder canonicalized below. */
    for(k=0;k<POLY_N;k++) {
        int32_t acc=0;
        for(i=0;i<POLY_N;i++) {
            int32_t term;
            j=(uint16_t)((k+POLY_N-i)&255u);
            term=(int32_t)((uint32_t)a->c[i]*b->c[j]);
            acc+=i>k ? -term : term;
            if((i&15u)==15u) acc%=POLY_Q;
        }
        ws->product.c[k]=poly_canonical(acc);
    }
    for(k=0;k<POLY_N;k++) out->c[k]=ws->product.c[k];
}
const uint16_t *poly_vector_at(const PolyVector *v,uint16_t p,uint16_t i)
{ return p<2 && i<POLY_N ? &v->p[p].c[i] : NULL; }
void poly_encode12(uint8_t out[384],const Polynomial *p)
{
    uint16_t i;for(i=0;i<128;i++) {
        uint16_t a=p->c[2*i],b=p->c[2*i+1];
        out[3*i]=(uint8_t)a;out[3*i+1]=(uint8_t)((a>>8)|((b&15u)<<4));out[3*i+2]=(uint8_t)(b>>4);
    }
}
void poly_demo(Polynomial *p)
{
    uint16_t i;for(i=0;i<POLY_N;i++) p->c[i]=(uint16_t)(((uint32_t)i*i*13u+(uint32_t)i*97u+41u)%POLY_Q);
    p->c[0]=3328;p->c[1]=1;p->c[254]=1664;p->c[255]=1665;
}
uint16_t poly_self_test(PolyVector *v,Polynomial *out,PolyWorkspace *ws,uint8_t encoded[384])
{
    uint16_t i,fail=0;
    if(poly_canonical(-1)!=3328 || poly_centered(1665)!=-1664 || poly_centered(1664)!=1664 ||
       poly_add_mod(3328,1)!=0 || poly_sub_mod(0,1)!=3328 || poly_mul_mod(3328,3328)!=1) fail|=1;
    for(i=0;i<POLY_N;i++) { v->p[0].c[i]=m03_a[i];v->p[1].c[i]=m03_b[i]; }
    poly_multiply(out,&v->p[0],&v->p[1],ws);
    for(i=0;i<POLY_N;i++) if(out->c[i]!=m03_product[i]) fail|=2;
    poly_demo(&v->p[0]);poly_encode12(encoded,&v->p[0]);
    if(encoded[0]!=0 || encoded[1]!=0x1D || encoded[2]!=0 || encoded[381]!=0x80 || encoded[382]!=0x16 || encoded[383]!=0x68) fail|=4;
    for(i=0;i<POLY_N;i++) { v->p[0].c[i]=0;v->p[1].c[i]=0; }
    v->p[0].c[1]=1;v->p[1].c[255]=1;poly_multiply(out,&v->p[0],&v->p[1],ws);
    for(i=0;i<POLY_N;i++) if(out->c[i]!=(i==0 ? 3328 : 0)) fail|=8;
    if(poly_vector_at(v,0,1)!=&v->p[0].c[1] || poly_vector_at(v,1,255)!=&v->p[1].c[255] || poly_vector_at(v,2,0)!=NULL || poly_vector_at(v,0,256)!=NULL) fail|=16;
    return fail;
}
uint16_t lab_reduce(int16_t a,uint16_t m) { int16_t r=(int16_t)(a%(int16_t)m);return (uint16_t)(r<0 ? r+(int16_t)m : r); }
uint16_t lab_power(uint16_t a,uint16_t e,uint16_t m) { uint16_t r=1;while(e--) r=(uint16_t)(((uint32_t)r*a)%m);return r; }
int16_t lab_inverse(uint16_t a,uint16_t m) { uint16_t i;for(i=1;i<m;i++) if(((uint32_t)a*i)%m==1) return (int16_t)i;return -1; }
