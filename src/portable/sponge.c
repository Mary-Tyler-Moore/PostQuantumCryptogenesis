#include "sponge.h"
static const uint8_t rotations[25]={0,1,62,28,27,36,44,6,55,20,3,10,43,25,39,41,45,15,21,8,18,2,61,56,14};
static const uint32_t rc_lo[24]={0x1,0x8082,0x808a,0x80008000,0x808b,0x80000001,0x80008081,0x8009,0x8a,0x88,0x80008009,0x8000000a,0x8000808b,0x8b,0x8089,0x8003,0x8002,0x80,0x800a,0x8000000a,0x80008081,0x8080,0x80000001,0x80008008};
static const uint32_t rc_hi[24]={0,0,0x80000000,0x80000000,0,0,0x80000000,0x80000000,0,0,0,0,0,0x80000000,0x80000000,0x80000000,0x80000000,0x80000000,0,0x80000000,0x80000000,0x80000000,0,0x80000000};
static uint64_t rotate64(uint64_t a,uint16_t n) { return n ? (a<<n)|(a>>(64-n)) : a; }
static void permutation64(Sponge *s)
{
    uint16_t r,x,y,i;
    for(r=0;r<24;r++) {
        for(x=0;x<5;x++) s->c.wide[x]=s->a.wide[x]^s->a.wide[x+5]^s->a.wide[x+10]^s->a.wide[x+15]^s->a.wide[x+20];
        for(x=0;x<5;x++) s->d.wide[x]=s->c.wide[(x+4)%5]^rotate64(s->c.wide[(x+1)%5],1);
        for(y=0;y<5;y++) for(x=0;x<5;x++) { i=(uint16_t)(x+5*y);s->a.wide[i]^=s->d.wide[x];s->b.wide[y+5*((2*x+3*y)%5)]=rotate64(s->a.wide[i],rotations[i]); }
        for(y=0;y<5;y++) for(x=0;x<5;x++) s->a.wide[x+5*y]=s->b.wide[x+5*y]^((~s->b.wide[(x+1)%5+5*y])&s->b.wide[(x+2)%5+5*y]);
        s->a.wide[0]^=(uint64_t)rc_lo[r]|((uint64_t)rc_hi[r]<<32);
    }
}
extern void cg_theta32(Sponge *s);
extern void cg_rhopi32(Sponge *s);
extern void cg_chi32(Sponge *s);
static void permutation32(Sponge *s){
 uint16_t r;for(r=0;r<24;r++){
  cg_theta32(s);cg_rhopi32(s);cg_chi32(s);
  s->a.pair[0].lo^=rc_lo[r];s->a.pair[0].hi^=rc_hi[r];
 }
}
static void permute(Sponge *s) { if(s->backend) permutation32(s);else permutation64(s); }
static void xor_byte(Sponge *s,uint16_t offset,uint8_t value)
{
    uint16_t lane=(uint16_t)(offset/8),shift=(uint16_t)((offset%8)*8);
    if(!s->backend) s->a.wide[lane]^=(uint64_t)value<<shift;
    else if(shift<32) s->a.pair[lane].lo^=(uint32_t)value<<shift;
    else s->a.pair[lane].hi^=(uint32_t)value<<(shift-32);
}
static uint8_t get_byte(const Sponge *s,uint16_t offset)
{
    uint16_t lane=(uint16_t)(offset/8),shift=(uint16_t)((offset%8)*8);
    if(!s->backend) return (uint8_t)(s->a.wide[lane]>>shift);
    return (uint8_t)(shift<32 ? s->a.pair[lane].lo>>shift : s->a.pair[lane].hi>>(shift-32));
}
void sponge_init(Sponge *s,uint16_t algorithm,uint16_t backend)
{
    uint16_t i;s->backend=backend;s->pos=0;s->finalized=0;
    s->rate=(uint16_t)(algorithm==1 ? 72 : algorithm==2 ? 168 : 136);s->suffix=(uint8_t)(algorithm<2 ? 6 : 31);
    for(i=0;i<25;i++) { if(backend) { s->a.pair[i].lo=0;s->a.pair[i].hi=0; }else s->a.wide[i]=0; }
}
int sponge_absorb(Sponge *s,const uint8_t *input,size_t length)
{
    if(s->finalized) return 0;
    while(length--) { xor_byte(s,s->pos++,*input++);if(s->pos==s->rate) { permute(s);s->pos=0; } }
    return 1;
}
void sponge_finalize(Sponge *s)
{
    if(s->finalized) return;
    xor_byte(s,s->pos,s->suffix);xor_byte(s,(uint16_t)(s->rate-1),0x80);permute(s);s->pos=0;s->finalized=1;
}
void sponge_squeeze(Sponge *s,uint8_t *out,size_t length)
{
    sponge_finalize(s);
    while(length--) { if(s->pos==s->rate) { permute(s);s->pos=0; }*out++=get_byte(s,s->pos++); }
}
void sponge_hash(Sponge *s,uint16_t algorithm,uint16_t backend,uint8_t *out,size_t outlen,const uint8_t *input,size_t inlen)
{ sponge_init(s,algorithm,backend);(void)sponge_absorb(s,input,inlen);sponge_squeeze(s,out,outlen); }
