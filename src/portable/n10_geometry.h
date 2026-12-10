#ifndef N10_GEOMETRY_H
#define N10_GEOMETRY_H
#include "geometry.h"
/* Independent geometry state. Angle uses 1/256 turns, with steps of 8.
 * Plane 0 selects X-W; plane 1 selects X-Y. Projection uses the unchanged
 * M2 Q8/Q14 geometry with scale 4 and pixel origin (128,64).
 * Frozen wire view: 16 pairs of BE signed16 coordinates (64 bytes), followed
 * by BE16 angle, BE16 plane, BE32 VBlank, BE32 generation, four zero bytes.
 * Caller owns state and output; buffers must not overlap. No allocation. */
typedef struct {
    Mesh mesh;
    Projection projection;
    uint16_t angle,plane;
    uint32_t vblank,generation;
} N10Geometry;
void n10_geometry_init(N10Geometry *s);
void n10_geometry_update(N10Geometry *s,uint8_t advance,uint8_t plane,uint32_t now);
void n10_geometry_step(N10Geometry *s,int16_t direction,uint8_t plane,uint32_t now);
void n10_geometry_snapshot(const N10Geometry *s,uint8_t out[80]);
#endif
