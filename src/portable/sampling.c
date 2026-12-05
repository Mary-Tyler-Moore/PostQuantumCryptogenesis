#include "sampling.h"
uint16_t sample_reject_triplet(uint16_t out[2],const uint8_t in[3])
{
    uint16_t n=0,a=(uint16_t)(in[0]|((uint16_t)(in[1]&15u)<<8)),b=(uint16_t)((in[1]>>4)|((uint16_t)in[2]<<4));
    if(a<3329) out[n++]=a;
    if(b<3329) out[n++]=b;
    return n;
}
uint32_t sample_matrix(NttPolynomial *out,const uint8_t rho[32],uint8_t row,uint8_t column,Sponge *s)
{
    uint16_t count=0,n,i,v[2];uint8_t bytes[3],suffix[2];uint32_t used=0;
    suffix[0]=column;suffix[1]=row;sponge_init(s,2,SPONGE_BACKEND);(void)sponge_absorb(s,rho,32);(void)sponge_absorb(s,suffix,2);
    while(count<256) { sponge_squeeze(s,bytes,3);used+=3;n=sample_reject_triplet(v,bytes);for(i=0;i<n && count<256;i++) out->c[count++]=v[i]; }
    return used;
}
void sample_noise(Polynomial *out,const uint8_t seed[32],uint8_t nonce,uint16_t eta,Sponge *s)
{
    uint32_t bits=0;uint16_t available=0,i,j;uint8_t byte;
    sponge_init(s,3,SPONGE_BACKEND);(void)sponge_absorb(s,seed,32);(void)sponge_absorb(s,&nonce,1);
    for(i=0;i<256;i++) {
        int16_t value=0;
        while(available<2*eta) { sponge_squeeze(s,&byte,1);bits|=(uint32_t)byte<<available;available=(uint16_t)(available+8); }
        for(j=0;j<eta;j++) value=(int16_t)(value+(int16_t)((bits>>j)&1u)-(int16_t)((bits>>(j+eta))&1u));
        bits>>=2*eta;available=(uint16_t)(available-2*eta);out->c[i]=poly_canonical(value);
    }
}
