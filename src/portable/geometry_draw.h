#ifndef GEOMETRY_DRAW_H
#define GEOMETRY_DRAW_H
#include "geometry.h"
#include "plot.h"
/* Renderer consumes immutable mesh/cache views; the math core has no Plot API. */
void wireframe_draw(Plot *p,const Mesh *m,const Projection *v,uint16_t first,uint16_t count);
#endif
