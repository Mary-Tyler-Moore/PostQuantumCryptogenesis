#include "m04.h"
#include "m04_fixtures.h"
#include "polynomial_fixture.h"
static int same(const uint16_t *a,const uint16_t *b) { uint16_t i;for(i=0;i<256;i++) if(a[i]!=b[i]) return 0;return 1; }
void m04_suite(M04Result *r,M04Workspace *w,PolyVector *data,Polynomial *out)
{
    static const uint16_t cases[8]={0,6,10,13,20,29,30,36};
    uint16_t i,j,b,eta,nonce;uint8_t seed[32];
    r->primitive=0;r->fixture=0;r->comparisons=0;
    for(i=0;i<32;i++) seed[i]=(uint8_t)i;
    for(i=0;i<8;i++) for(b=0;b<2;b++) {
        const M04HashFixture *h=&m04_hashes[cases[i]];
        sponge_init(&w->sponge,h->algorithm,b);
        for(j=0;j<h->length;j++) { uint8_t v=(uint8_t)(j*197u+11u);(void)sponge_absorb(&w->sponge,&v,1); }
        sponge_squeeze(&w->sponge,w->bytes,h->outlen);
        for(j=0;j<h->outlen;j++) if(w->bytes[j]!=m04_hash_bytes[h->offset+j]) { r->primitive=(uint16_t)(1+h->algorithm);r->fixture=cases[i];return; }
        r->comparisons++;
    }
    for(i=0;i<2;i++) {
        (void)sample_matrix(&w->ntt.a,seed,(uint8_t)i,(uint8_t)(1-i),&w->sponge);
        if(!same(w->ntt.a.c,i ? m04_matrix_10 : m04_matrix_01)) { r->primitive=5;r->fixture=i;return; }r->comparisons++;
    }
    for(eta=2;eta<=3;eta++) for(nonce=0;nonce<2;nonce++) {
        const uint16_t *expected=eta==2 ? (nonce ? m04_noise_2_1 : m04_noise_2_0) : (nonce ? m04_noise_3_1 : m04_noise_3_0);
        sample_noise(out,seed,(uint8_t)nonce,eta,&w->sponge);
        if(!same(out->c,expected)) { r->primitive=6;r->fixture=(uint16_t)(eta*10+nonce);return; }r->comparisons++;
    }
    poly_demo(&data->p[0]);ntt_forward(&w->ntt.a,&data->p[0]);
    if(!same(w->ntt.a.c,m04_forward_demo)) { r->primitive=7;return; }r->comparisons++;
    ntt_inverse(out,&w->ntt.a);if(!same(out->c,data->p[0].c)) { r->primitive=8;r->fixture=0;return; }r->comparisons++;
    for(i=0;i<256;i++) w->ntt.a.c[i]=(uint16_t)((i*17u+19u)%3329u);
    ntt_inverse(out,&w->ntt.a);if(!same(out->c,m04_inverse_external)) { r->primitive=8;r->fixture=1;return; }r->comparisons++;
    for(i=0;i<256;i++) { data->p[0].c[i]=m03_a[i];data->p[1].c[i]=m03_b[i]; }
    ntt_product(out,&data->p[0],&data->p[1],&w->ntt);
    if(!same(out->c,m03_product)) { r->primitive=9;return; }r->comparisons++;
}
