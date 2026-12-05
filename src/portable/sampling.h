#ifndef CRYPTOGENESIS_SAMPLING_H
#define CRYPTOGENESIS_SAMPLING_H
#include "sponge.h"
#include "ntt.h"
/* Fixed caller-owned 32-byte seed; all output coefficients fully overwritten.
 * Matrix output is NTT-domain canonical data, rho || column j || row i.
 * Return number of XOF bytes read (>=384; fixture exercises multiple blocks).
 * Noise output is coefficient-domain canonical data; eta exactly 2 or 3;
 * SHAKE256(seed || nonce), low bits first, eta positive minus eta negative bits.
 * No input/output/workspace overlap. Scratch is just the supplied Sponge. */
uint16_t sample_reject_triplet(uint16_t out[2],const uint8_t in[3]);
uint32_t sample_matrix(NttPolynomial *out,const uint8_t rho[32],uint8_t row,uint8_t column,Sponge *s);
void sample_noise(Polynomial *out,const uint8_t seed[32],uint8_t nonce,uint16_t eta,Sponge *s);
#endif
