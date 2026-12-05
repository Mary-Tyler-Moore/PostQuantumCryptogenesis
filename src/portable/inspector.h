#ifndef CRYPTOGENESIS_INSPECTOR_H
#define CRYPTOGENESIS_INSPECTOR_H
#include "polynomial.h"
#include "plot.h"
/* Immutable render request. view 0=coefficient bars, 1=row-major heatmap;
 * canonical 0=centered +/-1664, 1=canonical 0..3328. index 0..255.
 * lab mode 0=wrap, 1=circle, 2=powers, 3=inverse; m 2..24.
 * Selected text and pixels both use this snapshot until READY. */
typedef struct {
    uint16_t index,heatmap,canonical;
    uint16_t mode,modulus,factor,exponent;
    int16_t operand;
} InspectorPose;
void inspector_column(Plot *p,const Polynomial *a,const InspectorPose *pose,uint16_t index);
void lab_draw(Plot *p,const InspectorPose *pose,uint16_t item);
#endif
