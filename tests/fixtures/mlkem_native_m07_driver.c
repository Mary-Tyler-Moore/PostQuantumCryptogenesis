/* Original host-only binary fixture bridge for pinned mlkem-native v2.1.0. */
#include "mlkem_native.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv) {
 uint8_t ek[800],dk[1632],c[768],k[32],m[32];int r;
 if(argc!=2) return 1;
 if(!strcmp(argv[1],"enc")) { if(fread(ek,1,800,stdin)!=800 || fread(m,1,32,stdin)!=32) return 2;r=ref_enc_derand(c,k,ek,m);if(r) return 3;fwrite(c,1,768,stdout); }
 else { if(fread(dk,1,1632,stdin)!=1632 || fread(c,1,768,stdin)!=768) return 2;r=ref_dec(k,c,dk);if(r) return 3; }
 fwrite(k,1,32,stdout);return 0;
}
