#ifndef GEOMETRY_H
#define GEOMETRY_H
#include <stdint.h>
#define GEO_MAX_DIM 8
#define GEO_MAX_VERTICES 64
#define GEO_MAX_EDGES 192
/* World coordinates are Q8, each immutable component in [-8192,8192].
 * One selected plane rotates by angle/256 turns. Q14 axes are signed int16.
 * Round nearest, ties away from zero. Pixel origin (128,64), y up in world.
 * scale is integer pixels/world unit, 1..16. Bounds are proved in m02 notes. */
typedef struct {
    int16_t vertex[GEO_MAX_VERTICES][GEO_MAX_DIM];
    uint8_t edge[GEO_MAX_EDGES][2];
    uint16_t dim, vertices, edges;
} Mesh;
typedef struct { int16_t xy[GEO_MAX_VERTICES][2]; } Projection;
int32_t geo_round(int32_t value,int32_t divisor);
int16_t geo_sin(uint16_t angle);
void geo_axes(uint16_t dim,int16_t axes[2][GEO_MAX_DIM]);
void geo_rotate(const int16_t *in,int16_t *out,uint16_t dim,uint16_t a,uint16_t b,uint16_t angle);
void geo_project(const int16_t *in,uint16_t dim,const int16_t axes[2][GEO_MAX_DIM],uint16_t scale,int16_t out[2]);
/* kind 0=3x3x3 grid; 1=tesseract; 2=6D cube; 3=6D cross-polytope. */
void geo_mesh(Mesh *m,uint16_t kind);
void geo_plane(uint16_t dim,uint16_t plane,uint16_t *a,uint16_t *b);
void geo_cache(const Mesh *m,Projection *p,uint16_t angle,uint16_t plane,uint16_t scale);
typedef struct {
    int16_t basis[2][2];
    int16_t i,j;
    uint16_t zoom,equivalent,triangular;
} Lattice;
void lattice_init(Lattice *l,uint16_t triangular);
void lattice_change(Lattice *l,uint16_t equivalent);
void lattice_world(const Lattice *l,int16_t out[2]);
void lattice_segment(const Lattice *l,uint16_t segment,int16_t out[4],uint8_t *color);
#define LATTICE_SEGMENTS 34
#endif
