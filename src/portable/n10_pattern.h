#ifndef N10_PATTERN_H
#define N10_PATTERN_H
#include <stdint.h>
#define N10_PATTERN_MAX 5120u
#define N10_PATTERN_POINTS 160u
/* Fixed candidate region [-1,1]^6. Window shift[-4,4] units P_perp(e1)/4,
 * size[6,10] eighths. Seeds k=1,2,3,6, exact signed permutations.
 * Header32: version1,scene6,mode,seed,shift+4,size,edges_visible,reserved;
 * BE16 point/edge/departure counts,length; BE32 generation,VBlank;
 * BE16 verified source-edge count,6 reserved. Points8: BE16 candidateID,
 * signed16 x,y,color(1 stayed/3 arrival),0. Edge indices u8 pairs.
 * Departures6: ID,x,y. Padding zero to16bytes. Stable IDs, no pixel dedup. */
typedef struct {
 uint8_t wire[N10_PATTERN_MAX];
 uint16_t old[N10_PATTERN_POINTS];
 int8_t coords[N10_PATTERN_POINTS][6];
 uint16_t points,edges,departures,length,mode,seed,size,edges_visible;
 int16_t shift;
 uint32_t generation;
 uint8_t departures_visible;
} N10Pattern;
void n10_pattern_init(N10Pattern *s);
int n10_pattern_build(N10Pattern *s,uint8_t mode,int16_t shift,uint16_t size,uint8_t seed,uint8_t edges,uint32_t now);
#endif
