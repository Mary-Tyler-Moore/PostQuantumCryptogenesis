#include "kem.h"
static uint16_t decode_pair(const uint8_t *b,uint16_t odd)
{
 return odd ? (uint16_t)((b[1]>>4)+((uint16_t)b[2]<<4)) : (uint16_t)(b[0]+((uint16_t)(b[1]&15u)<<8));
}
static int canonical_key(const uint8_t *ek)
{
 uint16_t i;uint16_t bad=0;
 for(i=0;i<512;i++) bad|=(uint16_t)(decode_pair(ek+3*(i/2),i&1u)>=3329);
 return bad==0;
}
static void decode_ntt(NttPolynomial *p,const uint8_t *b)
{
 uint16_t i;for(i=0;i<256;i++) p->c[i]=(uint16_t)(decode_pair(b+3*(i/2),i&1u)%3329u);
}
/* Compress_d=round(2^d*x/q) mod2^d, exact integer rounding.
 * max numerator3328*1024+1664=3409536 in uint32.
 * Decompress_d=round(q*y/2^d), max3405567. */
static void encode_compressed(uint8_t *out,const Polynomial *p,uint16_t bits)
{
 uint16_t i,n=0,available=0;uint32_t buffer=0;
 for(i=0;i<256;i++) {
  uint16_t a=(uint16_t)((((uint32_t)p->c[i]<<bits)+1664u)/3329u)&(uint16_t)((1u<<bits)-1u);
  buffer|=(uint32_t)a<<available;available=(uint16_t)(available+bits);
  while(available>=8) { out[n++]=(uint8_t)buffer;buffer>>=8;available=(uint16_t)(available-8); }
 }
}
static void decode_compressed(Polynomial *p,const uint8_t *in,uint16_t bits)
{
 uint16_t i,n=0,available=0;uint32_t buffer=0;
 for(i=0;i<256;i++) {
  uint16_t a;
  while(available<bits) { buffer|=(uint32_t)in[n++]<<available;available=(uint16_t)(available+8); }
  a=(uint16_t)(buffer&((1u<<bits)-1u));buffer>>=bits;available=(uint16_t)(available-bits);
  p->c[i]=(uint16_t)(((uint32_t)a*3329u+(1u<<(bits-1)))>>bits);
 }
}
static void add_product(KemWorkspace *w)
{
 uint16_t k;ntt_base_product(&w->a,&w->a,&w->r[0]);
 for(k=0;k<256;k++) w->acc.c[k]=poly_add_mod(w->acc.c[k],w->a.c[k]);
}
/* K-PKE is internal. r parameter points to the stable expanded seed, m to a
 * distinct caller-owned32-byte message. Matrix expands one entry at a time. */
static void encrypt(uint8_t out[768],const uint8_t ek[800],const uint8_t m[32],const uint8_t r[32],KemWorkspace *w)
{
 uint16_t i,j,k;
 for(j=0;j<2;j++) { sample_noise(&w->value,r,(uint8_t)j,3,&w->sponge);ntt_forward(&w->r[j],&w->value); }
 for(i=0;i<2;i++) {
  for(k=0;k<256;k++) w->acc.c[k]=0;
  for(j=0;j<2;j++) {
   /* A^T[i,j]=A[j,i]; sampler absorbs rho || original column || row. */
   (void)sample_matrix(&w->a,ek+768,(uint8_t)j,(uint8_t)i,&w->sponge);
   ntt_base_product(&w->a,&w->a,&w->r[j]);
   for(k=0;k<256;k++) w->acc.c[k]=poly_add_mod(w->acc.c[k],w->a.c[k]);
  }
  ntt_inverse(&w->value,&w->acc);sample_noise(&w->noise,r,(uint8_t)(2+i),2,&w->sponge);
  poly_add(&w->value,&w->value,&w->noise);encode_compressed(out+320*i,&w->value,10);
 }
 for(k=0;k<256;k++) w->acc.c[k]=0;
 for(j=0;j<2;j++) {
  decode_ntt(&w->a,ek+384*j);ntt_base_product(&w->a,&w->a,&w->r[j]);
  for(k=0;k<256;k++) w->acc.c[k]=poly_add_mod(w->acc.c[k],w->a.c[k]);
 }
 ntt_inverse(&w->value,&w->acc);sample_noise(&w->noise,r,4,2,&w->sponge);poly_add(&w->value,&w->value,&w->noise);
 for(k=0;k<256;k++) w->value.c[k]=poly_add_mod(w->value.c[k],(uint16_t)(((m[k/8]>>(k%8))&1u)*1665u));
 encode_compressed(out+640,&w->value,4);
}
static void decrypt(uint8_t m[32],const uint8_t dk[1632],const uint8_t c[768],KemWorkspace *w)
{
 uint16_t j,k;for(k=0;k<256;k++) w->acc.c[k]=0;
 for(j=0;j<2;j++) {
  decode_compressed(&w->value,c+320*j,10);ntt_forward(&w->r[0],&w->value);decode_ntt(&w->a,dk+384*j);add_product(w);
 }
 ntt_inverse(&w->value,&w->acc);decode_compressed(&w->noise,c+640,4);
 for(k=0;k<32;k++) m[k]=0;
 for(k=0;k<256;k++) {
  uint16_t a=poly_sub_mod(w->noise.c[k],w->value.c[k]);
  uint16_t bit=(uint16_t)((((uint32_t)a<<1)+1664u)/3329u)&1u;
  m[k/8]|=(uint8_t)(bit<<(k%8));
 }
}
static void derive(KemWorkspace *w,const uint8_t m[32],const uint8_t hash[32])
{
 sponge_init(&w->sponge,1,SPONGE_BACKEND);(void)sponge_absorb(&w->sponge,m,32);(void)sponge_absorb(&w->sponge,hash,32);sponge_squeeze(&w->sponge,w->expanded,64);
}
int kem_encaps(uint8_t *c,size_t cn,uint8_t *secret,size_t kn,const uint8_t *ek,size_t en,const uint8_t *m,size_t mn,KemWorkspace *w)
{
 uint16_t i;
 if(cn!=768 || kn!=32 || en!=800 || mn!=32 || !c || !secret || !ek || !m || !w) return 1;
 if(!canonical_key(ek)) { lab_clear(w,sizeof(*w));return 2; }
 sponge_hash(&w->sponge,0,SPONGE_BACKEND,w->fallback,32,ek,800);derive(w,m,w->fallback);
 encrypt(c,ek,m,w->expanded+32,w);for(i=0;i<32;i++) secret[i]=w->expanded[i];lab_clear(w,sizeof(*w));return 0;
}
int kem_decaps(uint8_t *secret,size_t kn,const uint8_t *dk,size_t dn,const uint8_t *c,size_t cn,KemWorkspace *w)
{
 uint16_t i;uint32_t difference=0;uint8_t mask;
 if(kn!=32 || dn!=1632 || cn!=768 || !secret || !dk || !c || !w) return 1;
 sponge_hash(&w->sponge,0,SPONGE_BACKEND,w->fallback,32,dk+768,800);
 for(i=0;i<32;i++) difference|=(uint32_t)(w->fallback[i]^dk[1568+i]);
 if(difference) { lab_clear(w,sizeof(*w));return 2; }
 decrypt(w->message,dk,c,w);derive(w,w->message,dk+1568);encrypt(w->reencrypted,dk+768,w->message,w->expanded+32,w);
 /* J(z||c) is ALWAYS computed. Fixed768-byte comparison, no early exit. */
 sponge_init(&w->sponge,3,SPONGE_BACKEND);(void)sponge_absorb(&w->sponge,dk+1600,32);(void)sponge_absorb(&w->sponge,c,768);sponge_squeeze(&w->sponge,w->fallback,32);
 difference=0;for(i=0;i<768;i++) difference|=(uint32_t)(c[i]^w->reencrypted[i]);
 /* difference in0..255. Subtract wraps iff0; extract all-one/all-zero mask.
  * No ciphertext decision in return code, UI, events or instrumentation. */
 mask=(uint8_t)((difference-1u)>>8);
 for(i=0;i<32;i++) secret[i]=(uint8_t)((w->expanded[i]&mask)|(w->fallback[i]&(uint8_t)~mask));
 lab_clear(w,sizeof(*w));return 0;
}
