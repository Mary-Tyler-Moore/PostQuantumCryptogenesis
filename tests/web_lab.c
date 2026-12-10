#include "../src/portable/web_lab.h"
#include "../src/portable/m05_fixtures.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static WebLab s;
static unsigned rd(const unsigned char *p){return p[0]*256u+p[1];}
int main(void){unsigned char a[6]={7,0,0,0,0,0};unsigned i;Polynomial demo;assert(web_lab_action(&s,a,1));assert(s.checked);assert(lab_compare(s.ek,m05_fixtures[0].ek,800)==800);a[1]=1;assert(web_lab_action(&s,a,2));assert(s.enc_ok&&s.wire[43]);a[1]=2;assert(web_lab_action(&s,a,3));assert(rd(s.wire+6)==32&&s.wire[42]&&s.wire[43]);assert(!memcmp(s.wire+24,s.wire+32,8));a[0]=8;a[1]=0;a[2]=32;assert(web_lab_action(&s,a,4));assert(s.wire[3]&&rd(s.wire+22)==1&&rd(s.wire+24)==0);for(i=0;i<8;i++)assert((int16_t)rd(s.wire+32+i*2)==key_source(&s.work.geo.data,0,1,(uint16_t)i));a[0]=9;a[1]=1;a[2]=6;a[3]=127;assert(web_lab_action(&s,a,5));poly_demo(&demo);for(i=0;i<256;i++)assert(rd(s.wire+64+i*2)==demo.c[i]);a[2]=7;assert(!web_lab_valid(a));puts("Web lab: KEM full32, independent fixtures, geometry point32/reuse, final inverse normalization PASS");return 0;}
