#include "m04_display.h"
#include "m04_fixtures.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
static Plot plot;static Polynomial input;static NttPolynomial data;static NoiseHistogram h;
int main(int argc,char **argv)
{
 unsigned kind,dir,stage,ordinal,i,j,x,y;char file[512];Butterfly b;FILE *f;
 if(argc!=2)return 1;
 for(kind=0;kind<2;kind++) {
  const uint16_t *coeff=kind?m04_noise_3_0:m04_noise_2_0;
  for(i=0;i<256;i++) { input.c[i]=coeff[i]; }
  noise_histogram(&h,&input,(uint16_t)(kind+2));plot_init(&plot);plot_clear(&plot,0);
  for(i=0;i<7;i++)noise_draw(&plot,&h,(uint16_t)i);
  assert(h.mean1000==(kind?70:11));assert(h.variance1000==(kind?1416:980));
  if(!kind) { assert(plot_get(&plot,44,103)==1 && plot_get(&plot,44,102)==0);assert(plot_get(&plot,60,106)==2 && plot_get(&plot,60,105)==0); }
  snprintf(file,sizeof(file),"%s/noise-%u.pgm",argv[1],kind+2);f=fopen(file,"wb");if(!f)return 2;fprintf(f,"P5\n256 128\n255\n");for(y=0;y<128;y++)for(x=0;x<256;x++)fputc(plot_get(&plot,(uint16_t)x,(uint16_t)y),f);fclose(f);
 }
 for(dir=0;dir<2;dir++)for(stage=0;stage<7;stage++)for(ordinal=0;ordinal<2;ordinal++) {
  poly_demo(&input);for(i=0;i<256;i++)data.c[i]=dir?m04_forward_demo[i]:input.c[i];for(j=0;j<stage;j++)ntt_stage(&data,(uint16_t)j,(uint16_t)dir);
  ntt_inspect(&data,(uint16_t)stage,(uint16_t)dir,(uint16_t)ordinal,&b);plot_clear(&plot,0);for(i=0;i<256;i++)ntt_draw(&plot,&data,&b,(uint16_t)i);
  snprintf(file,sizeof(file),"%s/ntt-%u-%u-%u.pgm",argv[1],dir,stage,ordinal);f=fopen(file,"wb");if(!f)return 2;fprintf(f,"P5\n256 128\n255\n");for(y=0;y<128;y++)for(x=0;x<256;x++)fputc(plot_get(&plot,(uint16_t)x,(uint16_t)y),f);fclose(f);
  printf("%u %u %u %u %u %u %u %u %u %u\n",dir,stage,ordinal,b.first,b.second,b.twiddle,b.in0,b.in1,b.out0,b.out1);
 }
 puts("M4 display: histogram values/pixels and 28 NTT pose fixtures PASS");return 0;
}
