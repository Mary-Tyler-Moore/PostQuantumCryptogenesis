#ifndef CRYPTOGENESIS_SPONGE_H
#define CRYPTOGENESIS_SPONGE_H
#include <stdint.h>
#include <stddef.h>
/* FIPS 202 Keccak-f[1600], 24 rounds. Algorithm: 0 SHA3-256, 1 SHA3-512,
 * 2 SHAKE128, 3 SHAKE256. backend 0 readable 64-bit, 1 paired 32-bit.
 * All bytes enter/leave little-endian lanes explicitly, including on 68000.
 * Caller-owned scratch, no heap or large automatic arrays. Inputs/outputs must
 * be disjoint from the context. init -> absorb* -> finalize -> squeeze*.
 * SHA-3 callers squeeze only the specified 32/64 bytes; SHAKE is extensible.
 * absorb after finalize is rejected (returns 0). Zero-length operations valid. */
typedef struct { uint32_t lo,hi; } KeccakPair;
typedef union { uint64_t wide[25];KeccakPair pair[25]; } KeccakLanes;
typedef union { uint64_t wide[5];KeccakPair pair[5]; } KeccakColumns;
typedef struct {
    KeccakLanes a,b;KeccakColumns c,d;
    uint16_t rate,pos,finalized,backend;uint8_t suffix;
} Sponge;
#define SPONGE_BACKEND 1
void sponge_init(Sponge *s,uint16_t algorithm,uint16_t backend);
int sponge_absorb(Sponge *s,const uint8_t *input,size_t length);
void sponge_finalize(Sponge *s);
void sponge_squeeze(Sponge *s,uint8_t *out,size_t length);
void sponge_hash(Sponge *s,uint16_t algorithm,uint16_t backend,uint8_t *out,size_t outlen,const uint8_t *input,size_t inlen);
#endif
