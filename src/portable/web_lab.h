#ifndef WEB_LAB_H
#define WEB_LAB_H
#include "kem.h"
#include "key_geometry.h"
#include "scenes.h"
/* Disposable ACVP fixture only. Mutually exclusive scratch; no key bytes on wire.
 * Header64 explicit BE fields, followed by projected xy/coefficients/pixels.
 * Caller freezes wire until USB completes. Crypto outputs and scratch disjoint. */
#define WEB_LAB_MAX 1088u
typedef struct {
 uint8_t ek[800],dk[1632],cipher[768],secret[2][32];
 union { KeygenWorkspace keygen;KemWorkspace kem;
  struct {KeyGeometry data;Sponge sponge;NttPolynomial tmp;uint8_t seeds[64];} geo;
  NttPolynomial ntt;
 } work;
 uint8_t wire[WEB_LAB_MAX];
 uint16_t length,scene,stage,checked,derived,point,layer,enc_ok;
 uint32_t generation,graphics_start,graphics_finish;
 Scene graphics;
 uint16_t graphics_done;
} WebLab;
int web_lab_valid(const uint8_t args[6]);
int web_lab_action(WebLab *s,const uint8_t args[6],uint32_t now);
void web_lab_plot(WebLab *s,Plot *p);
void web_put16(uint8_t *p,uint16_t n);
void web_put32(uint8_t *p,uint32_t n);
#endif
