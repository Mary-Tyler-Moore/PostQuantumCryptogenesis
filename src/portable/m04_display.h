#ifndef CRYPTOGENESIS_M04_DISPLAY_H
#define CRYPTOGENESIS_M04_DISPLAY_H
#include "m04.h"
#include "plot.h"
/* Noise bins -3..3, N=256, common absolute count scale 0..128.
 * mean/variance are integer thousandths (truncate towards zero).
 * NTT plot is canonical 0..3328; two selected columns are white. */
typedef struct { uint16_t observed[7],theory[7];int16_t mean1000;uint16_t variance1000; } NoiseHistogram;
void noise_histogram(NoiseHistogram *h,const Polynomial *p,uint16_t eta);
void noise_draw(Plot *p,const NoiseHistogram *h,uint16_t bin);
void ntt_draw(Plot *p,const NttPolynomial *n,const Butterfly *b,uint16_t column);
#endif
