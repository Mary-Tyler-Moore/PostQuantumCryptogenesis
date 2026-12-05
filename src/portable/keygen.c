#include "keygen.h"
#include "encoding.h"
void lab_clear(void *memory,size_t bytes)
{
    volatile uint8_t *p=(volatile uint8_t *)memory;
    while(bytes--) *p++=0;
}
void ntt_encode12(uint8_t out[384],const NttPolynomial *p)
{
    uint16_t i;for(i=0;i<128;i++) encode12_pair(out+3*i,p->c[2*i],p->c[2*i+1]);
}
static void expand(KeygenWorkspace *w,const uint8_t d[32])
{
    const uint8_t k=2;
    sponge_init(&w->sponge,1,SPONGE_BACKEND);
    (void)sponge_absorb(&w->sponge,d,32);(void)sponge_absorb(&w->sponge,&k,1);
    sponge_squeeze(&w->sponge,w->seeds,64);
}
static void secrets(KeygenWorkspace *w)
{
    uint16_t j;for(j=0;j<2;j++) {
        sample_noise(&w->coefficient,w->seeds+32,(uint8_t)j,3,&w->sponge);
        ntt_forward(&w->secret[j],&w->coefficient);
    }
}
static void row_product(KeygenWorkspace *w,uint16_t row)
{
    uint16_t j,k;for(k=0;k<256;k++) w->row.c[k]=0;
    for(j=0;j<2;j++) {
        (void)sample_matrix(&w->matrix,w->seeds,(uint8_t)row,(uint8_t)j,&w->sponge);
        ntt_base_product(&w->product,&w->matrix,&w->secret[j]);
        for(k=0;k<256;k++) w->row.c[k]=poly_add_mod(w->row.c[k],w->product.c[k]);
    }
}
static void add_error(KeygenWorkspace *w,uint16_t row)
{
    uint16_t k;
    sample_noise(&w->coefficient,w->seeds+32,(uint8_t)(row+2),3,&w->sponge);
    ntt_forward(&w->product,&w->coefficient);
    for(k=0;k<256;k++) w->row.c[k]=poly_add_mod(w->row.c[k],w->product.c[k]);
}
void lab_keygen(uint8_t ek[800],uint8_t dk[1632],const uint8_t d[32],const uint8_t z[32],KeygenWorkspace *w)
{
    uint16_t i;expand(w,d);secrets(w);
    for(i=0;i<2;i++) ntt_encode12(dk+384*i,&w->secret[i]);
    for(i=0;i<2;i++) { row_product(w,i);add_error(w,i);ntt_encode12(ek+384*i,&w->row); }
    for(i=0;i<32;i++) ek[768+i]=w->seeds[i];
    for(i=0;i<800;i++) dk[768+i]=ek[i];
    sponge_hash(&w->sponge,0,SPONGE_BACKEND,dk+1568,32,ek,800);
    for(i=0;i<32;i++) dk[1600+i]=z[i];
    lab_clear(w,sizeof(*w));
}
void keygen_snapshot(NttPolynomial *out,uint16_t stage,uint16_t component,uint16_t row,uint16_t column,const uint8_t d[32],KeygenWorkspace *w)
{
    uint16_t i;expand(w,d);
    if(stage<4) {
        sample_noise(&w->coefficient,w->seeds+32,(uint8_t)(component+(stage>=2 ? 2 : 0)),3,&w->sponge);
        if(stage&1u) ntt_forward(out,&w->coefficient);
        else for(i=0;i<256;i++) out->c[i]=w->coefficient.c[i];
    } else if(stage==4) (void)sample_matrix(out,w->seeds,(uint8_t)row,(uint8_t)column,&w->sponge);
    else {
        secrets(w);row_product(w,row);if(stage>=6) add_error(w,row);
        for(i=0;i<256;i++) out->c[i]=w->row.c[i];
    }
    lab_clear(w,sizeof(*w));
}
uint16_t lab_compare(const uint8_t *a,const uint8_t *b,uint16_t bytes)
{
    uint16_t i,n=0;for(i=0;i<bytes;i++) if(a[i]==b[i]) n++;return n;
}
