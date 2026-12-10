#ifndef N10_GALLERY_H
#define N10_GALLERY_H
#include <stdint.h>
#include "geometry.h"
/* Scene 1 B6 cube: 64 points,192 edges,656 bytes; scene2 patch:61/108,
 * padded480 bytes; scene3 polygon:3..16 sides,padded112 bytes.
 * Header16: version,scene,step/sides,selected(255 absent),BE16 counts,
 * BE32 VBlank,generation. Then BE signed16 xy pairs and uint8 edge pairs.
 * All output padded to a16-byte boundary. Fixed maximum656, no pointers
 * or native structs on wire. Origin128,64, y down. Scale cube48/patch24.
 */
#define N10_GALLERY_MAX 656u
typedef struct {
 uint16_t step,scene,sides,points,edges,length;
 uint16_t angle[2],plane[2];
 Mesh mesh;
 Projection projection;
 uint32_t generation,vblank;
 uint8_t wire[N10_GALLERY_MAX];
} N10Gallery;
void n10_gallery_init(N10Gallery *s);
void n10_gallery_orbit(N10Gallery *s,uint8_t direction,uint32_t now,uint8_t out[16]);
void n10_gallery_prepare(N10Gallery *s,uint8_t scene,uint8_t sides,uint32_t now);
/* Scenes4/5: M2 grid/cube. Version2 header: angle,plane replace step,selected.
 * LOAD35 returns header,xy,edges (240/656 padded bytes). POSE36 returns
 * header,xy only (128/272 bytes). Same16-byte header, no native layouts.
 * Axis pairs follow geo_plane(), angles/256 turns, signed16 xy at scale10. */
void n10_gallery_wireframe(N10Gallery *s,uint8_t scene,uint8_t direction,uint8_t plane,uint8_t full,uint32_t now);
#endif
