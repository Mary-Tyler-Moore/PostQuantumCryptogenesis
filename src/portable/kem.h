#ifndef CRYPTOGENESIS_KEM_H
#define CRYPTOGENESIS_KEM_H
#include "keygen.h"
/* Final FIPS203 ML-KEM-512 checked deterministic laboratory API.
 * Outputs/inputs/workspace disjoint, naturally aligned. No partial overlap.
 * Fixed sizes c768,K32,ek800,dk1632,m32. Length/null checks precede reads.
 * Return 0 success,1 invalid length/pointer,2 key check failure. Correctly
 * sized ciphertexts with a checked dk ALWAYS return success and32 bytes.
 * No ciphertext validity decision is exposed. Public disposable lab only;
 * full backend timing/side-channel certification is outside this interface.
 * Workspace peak: 2 r NTTS +a/acc NTTS +2 coefficient polys +Sponge +
 * expanded64/message32/fallback32 +reencryption768. Wiped before return.
 * Canonical non-Montgomery representations, same bounds as M4/M5. */
typedef struct {
 NttPolynomial r[2],a,acc;
 Polynomial value,noise;
 Sponge sponge;
 uint8_t expanded[64],message[32],fallback[32],reencrypted[768];
} KemWorkspace;
int kem_encaps(uint8_t *ciphertext,size_t ciphertext_bytes,uint8_t *secret,size_t secret_bytes,const uint8_t *ek,size_t ek_bytes,const uint8_t *m,size_t m_bytes,KemWorkspace *w);
int kem_decaps(uint8_t *secret,size_t secret_bytes,const uint8_t *dk,size_t dk_bytes,const uint8_t *ciphertext,size_t ciphertext_bytes,KemWorkspace *w);
#endif
