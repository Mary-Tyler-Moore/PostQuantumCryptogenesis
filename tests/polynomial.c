#include "polynomial.h"
#include "polynomial_fixture.h"
#include "inspector.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
static unsigned long checks;
#define CHECK(x) do { ++checks;assert(x); } while(0)
static uint32_t seed=0xdecafbad;
static uint16_t random_coeff(void) { seed=seed*1664525u+1013904223u;return (uint16_t)(seed%3329u); }
static uint16_t reference_mod(int64_t v) { int64_t r=v%3329;return (uint16_t)(r<0 ? r+3329 : r); }
/* Independent ordinary convolution then folding, host-only int64_t and stack. */
static void reference(Polynomial *r,const Polynomial *a,const Polynomial *b)
{
    int64_t c[511]={0};unsigned i,j;
    for(i=0;i<256;i++) for(j=0;j<256;j++) c[i+j]+=(int64_t)a->c[i]*b->c[j];
    for(i=0;i<256;i++) r->c[i]=reference_mod(c[i]-(i<255 ? c[i+256] : 0));
}
static void equal(const Polynomial *a,const Polynomial *b) { unsigned i;for(i=0;i<256;i++) CHECK(a->c[i]==b->c[i]); }
static void save(const Plot *p,const char *dir,unsigned id)
{
    char file[512];FILE *f;unsigned x,y;
    if(!dir) return;
    snprintf(file,sizeof(file),"%s/polynomial-%u.pgm",dir,id);f=fopen(file,"wb");CHECK(f!=NULL);fprintf(f,"P5\n256 128\n255\n");
    for(y=0;y<128;y++) for(x=0;x<256;x++) fputc(plot_get(p,(uint16_t)x,(uint16_t)y),f);
    CHECK(fclose(f)==0);
}
int main(int argc,char **argv)
{
    Polynomial a,b,c,expected,r,tmp;PolyWorkspace ws;PolyVector vector;
    uint8_t encoded[384],bits[384]={0};unsigned i,j,k,n;Plot plot;InspectorPose pose={0,0,0,0,12,5,3,5};
    CHECK(sizeof(Polynomial)==512 && sizeof(PolyVector)==1024 && sizeof(PolyWorkspace)==512);
    for(i=0;i<3329;i++) {
        CHECK(poly_canonical((int32_t)i)==i);CHECK(poly_canonical((int32_t)i-3329)==i);
        CHECK(poly_centered((uint16_t)i)==(i>1664 ? (int32_t)i-3329 : (int32_t)i));
        for(j=0;j<3329;j+=127) { CHECK(poly_add_mod((uint16_t)i,(uint16_t)j)==(i+j)%3329);CHECK(poly_sub_mod((uint16_t)i,(uint16_t)j)==(i+3329-j)%3329);CHECK(poly_mul_mod((uint16_t)i,(uint16_t)j)==((uint64_t)i*j)%3329); }
    }
    CHECK(poly_canonical(INT32_MIN)==reference_mod(INT32_MIN));CHECK(poly_canonical(INT32_MAX)==reference_mod(INT32_MAX));
    for(i=0;i<256;i++) { a.c[i]=m03_a[i];b.c[i]=m03_b[i];expected.c[i]=m03_product[i]; }
    reference(&r,&a,&b);equal(&r,&expected);poly_multiply(&r,&a,&b,&ws);equal(&r,&expected);
    for(n=0;n<12;n++) {
        for(i=0;i<256;i++) { a.c[i]=random_coeff();b.c[i]=random_coeff();c.c[i]=random_coeff(); }
        reference(&expected,&a,&b);poly_multiply(&r,&a,&b,&ws);equal(&r,&expected);
        tmp=a;poly_multiply(&tmp,&tmp,&b,&ws);equal(&tmp,&expected);
        tmp=b;poly_multiply(&tmp,&a,&tmp,&ws);equal(&tmp,&expected);
        poly_add(&tmp,&b,&c);poly_multiply(&r,&a,&tmp,&ws);
        reference(&expected,&a,&b);reference(&tmp,&a,&c);poly_add(&expected,&expected,&tmp);equal(&r,&expected);
        tmp=a;poly_add(&tmp,&tmp,&b);for(i=0;i<256;i++) CHECK(tmp.c[i]==(a.c[i]+b.c[i])%3329);
    }
    for(n=0;n<4;n++) {
        for(i=0;i<256;i++) { a.c[i]=(uint16_t)(n==3 ? 3328 : 0);b.c[i]=(uint16_t)(n==3 ? 3328 : i%3329); }
        if(n==1) a.c[0]=1;
        if(n==2) { a.c[1]=1;for(i=0;i<256;i++) b.c[i]=0;b.c[255]=1; }
        reference(&expected,&a,&b);poly_multiply(&r,&a,&b,&ws);equal(&r,&expected);
        if(n==2) { CHECK(r.c[0]==3328);for(i=1;i<256;i++) CHECK(r.c[i]==0); }
    }
    CHECK(poly_self_test(&vector,&r,&ws,encoded)==0);
    poly_demo(&a);poly_encode12(encoded,&a);
    for(i=0;i<256;i++) for(j=0;j<12;j++) if(a.c[i]&(1u<<j)) { k=i*12+j;bits[k/8]|=(uint8_t)(1u<<(k%8)); }
    for(i=0;i<384;i++) CHECK(encoded[i]==bits[i]);
    CHECK(encoded[0]==0 && encoded[1]==0x1D && encoded[2]==0 && encoded[381]==0x80 && encoded[382]==0x16 && encoded[383]==0x68);
    CHECK(a.c[0]==3328 && a.c[1]==1 && a.c[254]==1664 && a.c[255]==1665);
    CHECK(poly_vector_at(&vector,0,0)==&vector.p[0].c[0]);CHECK(poly_vector_at(&vector,1,255)==&vector.p[1].c[255]);CHECK(poly_vector_at(&vector,2,0)==NULL);CHECK(poly_vector_at(&vector,0,256)==NULL);
    for(i=2;i<=24;i++) for(j=0;j<i;j++) {
        int16_t inv=lab_inverse((uint16_t)j,(uint16_t)i);unsigned exists=0;
        for(k=1;k<i;k++) if(j*k%i==1) exists=1;
        CHECK((inv>=0)==(int)exists);if(inv>=0) CHECK(j*(unsigned)inv%i==1);
        for(k=0;k<16;k++) { unsigned value=1,t;for(t=0;t<k;t++) value=value*j%i;CHECK(lab_power((uint16_t)j,(uint16_t)k,(uint16_t)i)==value); }
        for(k=0;k<=96;k++) CHECK(lab_reduce((int16_t)((int)k-48),(uint16_t)i)==(uint16_t)(((int)k-48+48*(int)i)%(int)i));
    }
    CHECK(lab_inverse(5,12)==5 && lab_inverse(6,12)==-1);
    /* Independently specified edge pixels and row-major selected borders. */
    for(n=0;n<9;n++) {
        pose.index=(uint16_t)(n==0 ? 0 : n==1 ? 255 : n==2 ? 15 : n==3 ? 16 : n==7 ? 0 : n==8 ? 1 : 255);
        pose.heatmap=(uint16_t)(n>=2 && n!=6 && n!=8);pose.canonical=(uint16_t)(n==6);plot_init(&plot);plot_clear(&plot,0);
        for(i=0;i<256;i++) inspector_column(&plot,&a,&pose,(uint16_t)i);
        if(!pose.heatmap) { for(j=0;j<128;j++) CHECK(plot_get(&plot,pose.index,(uint16_t)j)==3); }
        else {
            unsigned left=(pose.index%16)*16,top=(pose.index/16)*8;
            for(i=0;i<16;i++) CHECK(plot_get(&plot,(uint16_t)(left+i),(uint16_t)top)==3);
            for(i=0;i<8;i++) CHECK(plot_get(&plot,(uint16_t)(left+15),(uint16_t)(top+i))==3);
        }
        save(&plot,argc>1 ? argv[1] : NULL,n);
    }
    for(n=0;n<7;n++) {
        pose.mode=(uint16_t)(n==0 ? 0 : n<3 ? 1 : n<5 ? 2 : 3);
        pose.modulus=12;pose.factor=(uint16_t)(n==2 ? 6 : 5);pose.exponent=(uint16_t)(n==4 ? 4 : 3);pose.operand=(int16_t)(n==6 ? 6 : 5);
        plot_clear(&plot,0);for(i=0;i<256;i++) lab_draw(&plot,&pose,(uint16_t)i);
        if(argc>1) {
            char name[512];FILE *f;unsigned x,y;
            snprintf(name,sizeof(name),"%s/lab-%u.pgm",argv[1],n);f=fopen(name,"wb");CHECK(f!=NULL);fprintf(f,"P5\n256 128\n255\n");
            for(y=0;y<128;y++) for(x=0;x<256;x++) fputc(plot_get(&plot,(uint16_t)x,(uint16_t)y),f);
            CHECK(fclose(f)==0);
        }
    }
    printf("M3 arithmetic, independent convolution, ByteEncode_12 and inspector: %lu assertions PASS\n",checks);return 0;
}
