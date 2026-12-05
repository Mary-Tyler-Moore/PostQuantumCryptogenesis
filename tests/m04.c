#include "m04.h"
#include "fixtures/m04-nist.h"
#include "m04_fixtures.h"
#include "polynomial_fixture.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned long checks;
#define CHECK(x) do { checks++;assert(x); } while(0)
static uint16_t mod(int64_t v) { int64_t r=v%3329;return (uint16_t)(r<0?r+3329:r); }
static uint16_t power(uint16_t a,unsigned n) { uint64_t r=1;while(n--) r=r*a%3329;return (uint16_t)r; }
static unsigned reverse(unsigned n) { unsigned i,r=0;for(i=0;i<7;i++) { r=r*2+(n&1);n>>=1; }return r; }
static void equal(const uint16_t *a,const uint16_t *b) { unsigned i;for(i=0;i<256;i++) CHECK(a[i]==b[i]); }
int main(void)
{
    M04Workspace w;M04Result result;PolyVector data;Polynomial out,reference;PolyWorkspace school;
    uint8_t msg[169],a[400],b[400],seed[32];unsigned i,j,k,backend,n,eta,nonce;
    for(i=0;i<169;i++) msg[i]=(uint8_t)(197*i+11);
    for(i=0;i<32;i++) seed[i]=(uint8_t)i;
    /* Published SHA3-256 empty known answer, checked as all 32 bytes. */
    { static const uint8_t known[32]={0xa7,0xff,0xc6,0xf8,0xbf,0x1e,0xd7,0x66,0x51,0xc1,0x47,0x56,0xa0,0x61,0xd6,0x62,0xf5,0x80,0xff,0x4d,0xe4,0x3b,0x49,0xfa,0x82,0xd8,0x0a,0x4b,0x80,0xf8,0x43,0x4a};CHECK(memcmp(known,m04_hash_bytes,32)==0); }
    for(backend=0;backend<2;backend++) for(n=0;n<8;n++) {
        const NistFixture *f=&m04_nist[n];
        sponge_hash(&w.sponge,f->algorithm,(uint16_t)backend,a,f->outlen,&f->message,f->length);
        for(i=0;i<f->outlen;i++) CHECK(a[i]==f->output[i]);
    }
    for(backend=0;backend<2;backend++) for(n=0;n<40;n++) {
        const M04HashFixture *f=&m04_hashes[n];size_t pos,chunk;
        sponge_hash(&w.sponge,f->algorithm,(uint16_t)backend,a,f->outlen,msg,f->length);
        for(i=0;i<f->outlen;i++) CHECK(a[i]==m04_hash_bytes[f->offset+i]);
        sponge_init(&w.sponge,f->algorithm,(uint16_t)backend);pos=0;
        CHECK(sponge_absorb(&w.sponge,NULL,0));
        while(pos<f->length) { chunk=(pos%17)+1;if(chunk>f->length-pos) chunk=f->length-pos;CHECK(sponge_absorb(&w.sponge,msg+pos,chunk));pos+=chunk; }
        sponge_finalize(&w.sponge);sponge_finalize(&w.sponge);CHECK(!sponge_absorb(&w.sponge,msg,1));
        pos=0;while(pos<f->outlen) { chunk=(pos%139)+1;if(chunk>f->outlen-pos) chunk=f->outlen-pos;sponge_squeeze(&w.sponge,b+pos,chunk);pos+=chunk; }
        for(i=0;i<f->outlen;i++) CHECK(a[i]==b[i]);
    }
    { uint16_t v[2];const uint8_t t0[3]={0,0x1d,0xd0},t1[3]={0xff,0xff,0xff},t2[3]={1,0x0d,0};CHECK(sample_reject_triplet(v,t0)==1 && v[0]==3328);CHECK(sample_reject_triplet(v,t1)==0);CHECK(sample_reject_triplet(v,t2)==1 && v[0]==0); }
    for(i=0;i<2;i++) { uint32_t used=sample_matrix(&w.ntt.a,seed,(uint8_t)i,(uint8_t)(1-i),&w.sponge);CHECK(used==(i?477u:468u));equal(w.ntt.a.c,i?m04_matrix_10:m04_matrix_01); }
    for(eta=2;eta<=3;eta++) for(nonce=0;nonce<2;nonce++) {
        const uint16_t *expected=eta==2 ? (nonce?m04_noise_2_1:m04_noise_2_0) : (nonce?m04_noise_3_1:m04_noise_3_0);
        sample_noise(&out,seed,(uint8_t)nonce,(uint16_t)eta,&w.sponge);equal(out.c,expected);
        for(i=0;i<256;i++) CHECK(poly_centered(out.c[i])>=-(int)eta && poly_centered(out.c[i])<=(int)eta);
    }
    poly_demo(&data.p[0]);ntt_forward(&w.ntt.a,&data.p[0]);equal(w.ntt.a.c,m04_forward_demo);
    /* Direct mathematical evaluation in each quadratic factor, independent of butterflies. */
    for(i=0;i<128;i++) { uint16_t z=power(17,2*reverse(i)+1);uint64_t x=1,s0=0,s1=0;for(j=0;j<128;j++) { s0+=(uint64_t)data.p[0].c[2*j]*x;s1+=(uint64_t)data.p[0].c[2*j+1]*x;x=x*z%3329; }CHECK(w.ntt.a.c[2*i]==s0%3329);CHECK(w.ntt.a.c[2*i+1]==s1%3329); }
    ntt_inverse(&out,&w.ntt.a);equal(out.c,data.p[0].c);
    for(i=0;i<256;i++) w.ntt.a.c[i]=(uint16_t)((i*17+19)%3329);
    ntt_inverse(&out,&w.ntt.a);equal(out.c,m04_inverse_external);
    for(n=0;n<5;n++) {
        for(i=0;i<256;i++) data.p[0].c[i]=(uint16_t)(n==3 ? 3328 : n==4 ? (i*29u+7u)%3329u : 0);
        if(n==1)data.p[0].c[0]=1;
        if(n==2)data.p[0].c[255]=1;
        ntt_forward(&w.ntt.a,&data.p[0]);ntt_inverse(&out,&w.ntt.a);equal(out.c,data.p[0].c);
    }
    for(n=0;n<9;n++) {
        uint32_t state=0x12345678u+n;
        for(i=0;i<256;i++) { state=state*1664525u+1013904223u;data.p[0].c[i]=(uint16_t)(state%3329u);state=state*1664525u+1013904223u;data.p[1].c[i]=(uint16_t)(state%3329u); }
        if(n<3) { for(i=0;i<256;i++) { data.p[0].c[i]=0;data.p[1].c[i]=(uint16_t)(n==2 ? 0 : i); }if(n==1)data.p[0].c[0]=1;if(n==2) { data.p[0].c[1]=1;data.p[1].c[255]=1; } }
        if(n==3)for(i=0;i<256;i++) { data.p[0].c[i]=3328;data.p[1].c[i]=3328; }
        poly_multiply(&reference,&data.p[0],&data.p[1],&school);ntt_product(&out,&data.p[0],&data.p[1],&w.ntt);equal(out.c,reference.c);
        if(n==2) { CHECK(out.c[0]==3328);for(i=1;i<256;i++) CHECK(out.c[i]==0); }
        ntt_product(&data.p[0],&data.p[0],&data.p[1],&w.ntt);equal(data.p[0].c,reference.c);
    }
    for(backend=0;backend<2;backend++) for(n=0;n<7;n++) {
        Butterfly selected;uint16_t len=(uint16_t)(backend?2u<<n:128u>>n);unsigned ordinal=17,group=ordinal/len,base=128/len;
        poly_demo(&data.p[0]);for(i=0;i<256;i++) w.ntt.a.c[i]=backend?m04_forward_demo[i]:data.p[0].c[i];
        for(i=0;i<n;i++) ntt_stage(&w.ntt.a,(uint16_t)i,(uint16_t)backend);
        ntt_inspect(&w.ntt.a,(uint16_t)n,(uint16_t)backend,(uint16_t)ordinal,&selected);
        CHECK(selected.first==2*len*group+ordinal%len);CHECK(selected.second==selected.first+len);
        k=power(17,reverse(base+group));if(backend) k=power((uint16_t)k,3327);CHECK(selected.twiddle==k);
        if(!backend) { CHECK(selected.out0==mod(selected.in0+(int64_t)k*selected.in1));CHECK(selected.out1==mod(selected.in0-(int64_t)k*selected.in1)); }
        else { unsigned scale=n==6?3303:1;CHECK(selected.out0==mod((int64_t)(selected.in0+selected.in1)*scale));CHECK(selected.out1==mod((int64_t)(selected.in0-selected.in1)*k*scale)); }
    }
    m04_suite(&result,&w,&data,&out);CHECK(result.primitive==0);CHECK(result.comparisons==26);
    { uint32_t sum=0;for(i=0;i<256;i++)sum+=out.c[i];CHECK(sum==421908); }
    printf("M4 sponge/sampling/NTT: %lu assertions PASS; workspace=%lu Sponge=%lu\n",checks,(unsigned long)sizeof(w),(unsigned long)sizeof(Sponge));return 0;
}
