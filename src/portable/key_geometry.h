#ifndef CRYPTOGENESIS_KEY_GEOMETRY_H
#define CRYPTOGENESIS_KEY_GEOMETRY_H
#include "keygen.h"
#include "geometry.h"
#include "plot.h"
/* Coefficient-domain canonical cache: layer 0=s,1=e,2=t; component 0 then 1.
 * 3072 bytes, reused storage after keygen workspace lifetime ends.
 * Derivation: s/e sample directly; t decodes generated ek then inverse NTT.
 * All buffers disjoint. Scratch: Sponge + one NTT + 64 seed bytes, caller owned. */
typedef struct { PolyVector layer[3]; } KeyGeometry;
typedef struct {
    uint16_t mode,layer,point,angle[3],zoom,normalize,independent,component;
} KeyView;
/* modes: 0 overlay groups8,1 three panels groups8,2 orbit256,3 orbit512,
 * 4 radial encoding (selected component),5 FP1 serialized-key hash encoding.
 * zoom 0..4 -> absolute units/pixel 128,64,32,16,8. normalized units/pixel:
 * s/e 1/16, t 32; these intentionally lose magnitude comparability.
 * Angles are /256 turns. Quantitative default: shared angle, absolute scale.
 * G8-SP1 weights x on 0,2,4,6: +1,-1,+1,-1; y on 1,3,5,7 likewise.
 * HV-SP1 streams full 256/512 input: x at indices mod64=0, y mod64=32,
 * alternating sign each 64. 512 path applies shift within EACH component.
 * Per-axis |sum|<=4*1664 grouped or256, <=8*1664 full512.
 * Rotation Q14: |x*c-y*s|<=2*13312*16384=436207616 < INT32_MAX.
 * Small normalized coefficients bounded 3; projected pixels <=1536.
 * round nearest ties away from zero. Screen x right,y down, origin128,64.
 * Separate from M2's <=8 Q8 geo_project contract. No dense 512D multiply. */
void key_geometry_derive(KeyGeometry *out,const uint8_t d[32],const uint8_t ek[800],Sponge *s,NttPolynomial *tmp,uint8_t seeds[64]);
void key_view_default(KeyView *v);
int16_t key_source(const KeyGeometry *g,uint16_t layer,uint16_t component,uint16_t index);
int16_t key_shifted(const PolyVector *v,uint16_t component,uint16_t index,uint16_t shift);
void key_group_sum(const KeyGeometry *g,uint16_t layer,uint16_t point,int32_t out[2]);
void key_orbit_sum(const KeyGeometry *g,uint16_t layer,uint16_t component,uint16_t dimensions,uint16_t shift,int32_t out[2]);
void key_screen(const int32_t sum[2],const KeyView *v,uint16_t layer,int16_t out[2]);
/* Draw one selected cached sample: groups64, orbit32 shifts0..496 stride16,
 * radial256 coefficient-index spokes (encoding only),
 * fingerprint64 MSB-first bits (FP1 SHA3-256 ek first8 bytes). */
/* Cache only 32 projected orbit points in caller-owned existing Projection.
 * Never cache shifted coefficient vectors. */
void key_orbit_cache(Projection *cache,const KeyGeometry *g,const KeyView *v);
void key_orbit_draw(Plot *p,const Projection *cache,const KeyView *v,uint16_t sample);
void key_geometry_draw(Plot *p,const KeyGeometry *g,const KeyView *v,const uint8_t fingerprint[8],uint16_t sample);
#endif
