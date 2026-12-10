/* Original binary bridge, extending tests/fixtures/mlkem_native_m07_driver.c.
 * Independent pinned mlkem-native only; never linked into the Genesis ROM. */
#include "mlkem_native.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void clear(void *p,size_t n) {volatile uint8_t *v=p;while(n--)*v++=0;}
int main(int argc,char **argv) {
 uint8_t ek[800],dk[1632],c[768],k[32],coins[64];int r=2;
 if(argc!=2)return 1;
 if(!strcmp(argv[1],"keygen")) {
  if(fread(coins,1,64,stdin)!=64 || fgetc(stdin)!=EOF)goto done;
  r=ref_keypair_derand(ek,dk,coins);if(r)goto done;
  if(fwrite(ek,1,800,stdout)!=800 || fwrite(dk,1,1632,stdout)!=1632)r=3;
 } else if(!strcmp(argv[1],"enc")) {
  if(fread(ek,1,800,stdin)!=800 || fread(coins,1,32,stdin)!=32 || fgetc(stdin)!=EOF)goto done;
  r=ref_enc_derand(c,k,ek,coins);if(r)goto done;
  if(fwrite(c,1,768,stdout)!=768 || fwrite(k,1,32,stdout)!=32)r=3;
 } else if(!strcmp(argv[1],"dec")) {
  if(fread(dk,1,1632,stdin)!=1632 || fread(c,1,768,stdin)!=768 || fgetc(stdin)!=EOF)goto done;
  r=ref_dec(k,c,dk);if(r)goto done;
  if(fwrite(k,1,32,stdout)!=32)r=3;
 }
 done:clear(ek,sizeof(ek));clear(dk,sizeof(dk));clear(c,sizeof(c));clear(k,sizeof(k));clear(coins,sizeof(coins));return r;
}
