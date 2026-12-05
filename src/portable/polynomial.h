#ifndef CRYPTOGENESIS_POLYNOMIAL_H
#define CRYPTOGENESIS_POLYNOMIAL_H
#include <stdint.h>
#define POLY_N 256
#define POLY_Q 3329
/* Coefficient domain, increasing powers, canonical uint16_t 0..3328.
 * Poly=512 bytes, PolyVector=1024, PolyWorkspace=512; no large stack arrays.
 * All objects naturally word aligned. No packed structs or type punning.
 * Scalar canonicalization accepts every int32_t; centered input is canonical.
 * add/sub/mul accept canonical residues. Polynomial outputs may alias inputs.
 * Multiplication workspace must be disjoint from both inputs and output.
 * No partial object overlaps. ByteEncode_12 output (384 bytes) is disjoint.
 * These are arithmetic baselines, not a constant-time cryptographic backend. */
typedef struct { uint16_t c[POLY_N]; } Polynomial;
typedef struct { Polynomial p[2]; } PolyVector;
typedef struct { Polynomial product; } PolyWorkspace;
uint16_t poly_canonical(int32_t a);
int16_t poly_centered(uint16_t a);
uint16_t poly_add_mod(uint16_t a,uint16_t b);
uint16_t poly_sub_mod(uint16_t a,uint16_t b);
uint16_t poly_mul_mod(uint16_t a,uint16_t b);
void poly_add(Polynomial *out,const Polynomial *a,const Polynomial *b);
void poly_multiply(Polynomial *out,const Polynomial *a,const Polynomial *b,PolyWorkspace *ws);
/* Returns NULL on invalid polynomial/coefficient indices. */
const uint16_t *poly_vector_at(const PolyVector *v,uint16_t polynomial,uint16_t coefficient);
void poly_encode12(uint8_t out[384],const Polynomial *p);
/* Disposable deterministic inspector fixture DEMO-3329-1, not a key/secret. */
void poly_demo(Polynomial *p);
/* Independent ROM fixture uses caller-owned static storage. 0=success;
 * nonzero bits: scalar 1, product 2, packing 4, monomial 8, vector 16. */
uint16_t poly_self_test(PolyVector *v,Polynomial *out,PolyWorkspace *ws,uint8_t encoded[384]);
/* Adjustable educational lab: modulus 2..24, signed a [-48,48], exponent 0..15.
 * inverse returns -1 if absent. Separate from the fixed polynomial modulus. */
uint16_t lab_reduce(int16_t a,uint16_t modulus);
uint16_t lab_power(uint16_t a,uint16_t exponent,uint16_t modulus);
int16_t lab_inverse(uint16_t a,uint16_t modulus);
#endif
