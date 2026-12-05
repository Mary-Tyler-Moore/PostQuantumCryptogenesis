#ifndef CRYPTOGENESIS_NTT_H
#define CRYPTOGENESIS_NTT_H
#include "polynomial.h"
/* Canonical, non-Montgomery incomplete ML-KEM NTT, 128 quadratic pairs.
 * Twiddle k=17^BitRev7(k) mod3329; seven layers, lengths 128..2.
 * Base pair i represents mod X^2 - 17^(2*BitRev7(i)+1).
 * Every butterfly canonicalizes: inputs/outputs 0..3328, sums <=6656,
 * products <=11075584 (uint32_t). Inverse uses inverse twiddles and divides
 * by 128 (3303 mod3329) after layer 7. No implicit Montgomery scaling.
 * NttPolynomial is deliberately distinct from coefficient Polynomial.
 * stage 0..6; ordinal 0..127. final inverse outputs include normalization.
 * Output may exactly alias a base-product input, not overlap partially.
 * ntt_product workspace disjoint from inputs/output; output may alias inputs. */
typedef struct { uint16_t c[256]; } NttPolynomial;
typedef struct { NttPolynomial a,b; } NttWorkspace;
typedef struct { uint16_t first,second,twiddle,in0,in1,out0,out1; } Butterfly;
void ntt_forward(NttPolynomial *out,const Polynomial *in);
void ntt_inverse(Polynomial *out,NttPolynomial *work);
void ntt_stage(NttPolynomial *p,uint16_t stage,uint16_t inverse);
void ntt_inspect(NttPolynomial *p,uint16_t stage,uint16_t inverse,uint16_t ordinal,Butterfly *out);
void ntt_base_product(NttPolynomial *out,const NttPolynomial *a,const NttPolynomial *b);
void ntt_product(Polynomial *out,const Polynomial *a,const Polynomial *b,NttWorkspace *ws);
#endif
