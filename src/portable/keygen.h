#ifndef CRYPTOGENESIS_KEYGEN_H
#define CRYPTOGENESIS_KEYGEN_H
#include "sampling.h"
/* FIPS 203 Algorithms 13/16, ML-KEM-512 only. Disposable deterministic lab.
 * Separate d,z: 32 bytes each. ek=800, dk=1632. All buffers and workspace
 * mutually disjoint, naturally aligned, no partial overlap. No heap/SGDK.
 * Workspace fully live at peak: two secret NTTs + three temporary NTTs +
 * one coefficient polynomial + sponge + rho/sigma (target 3626 bytes).
 * Canonical coefficients and non-Montgomery NTT data, increasing indices.
 * One matrix entry at a time. All arithmetic bounds inherited from M4.
 * Workspace wiped before return; caller must clear outputs at session exit. */
typedef struct {
    NttPolynomial secret[2],matrix,product,row;
    Polynomial coefficient;
    Sponge sponge;
    uint8_t seeds[64];
} KeygenWorkspace;
void ntt_encode12(uint8_t out[384],const NttPolynomial *p);
void lab_keygen(uint8_t ek[800],uint8_t dk[1632],const uint8_t d[32],const uint8_t z[32],KeygenWorkspace *ws);
/* One bounded snapshot, replayed from d. Stage 0=s coefficient,1=s NTT,
 * 2=e coefficient,3=e NTT,4=A[row,column],5=row product before error,
 * 6=sum with e_hat,7=public vector. component,row,column each 0 or 1.
 * stage 0/2 output canonical encoding of small signed coefficients;
 * all other snapshots NTT canonical. Workspace wiped before return. */
void keygen_snapshot(NttPolynomial *out,uint16_t stage,uint16_t component,uint16_t row,uint16_t column,const uint8_t d[32],KeygenWorkspace *ws);
void lab_clear(void *memory,size_t bytes);
/* Full byte comparison; returns number of matching bytes. No digest shortcut.
 * Disposable public fixtures only. This diagnostic is not a secret comparator. */
uint16_t lab_compare(const uint8_t *actual,const uint8_t *expected,uint16_t bytes);
#endif
