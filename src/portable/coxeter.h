#ifndef CRYPTOGENESIS_COXETER_H
#define CRYPTOGENESIS_COXETER_H
#include "geometry.h"
#include "plot.h"
/* COXETER-1:0 B6 cube (q2 Cartesian),1 B6 roots(q2),2 E6 roots(integer
 * simple-root coefficients),3 F4 roots(q2),4 E8 roots(q2). E8 order30;
 * others order12. Axes are orthonormal ambient plane, Q14 quantization.
 * In E6 the stored weights are dot(axis,simple_root), not Cartesian axes.
 * Each object generates its original vertex; signed/permutation/rational
 * Coxeter matrices act exactly before projection. No floating point in ROM.
 * Input limits: cube +/-1 q2, roots +/-2 q2 or E6 coefficients0..3 and signs.
 * Max action numerator8*4*3=96. Projection <=sum |coord|*|Q14weight|,
 * conservative E6 6*3*32768=589824, scale<=52 ->30670848 < INT32_MAX.
 * Divisor32768 for doubled coordinates,16384 for E6. Round nearest ties away.
 * Origin128,64; x right,y down. Pixel error bound<1 vs wide host reference. */
uint16_t cox_count(uint16_t object);
uint16_t cox_order(uint16_t object);
uint16_t cox_dimension(uint16_t object);
void cox_vertex(uint16_t object,uint16_t index,int16_t out[8]);
void cox_action(uint16_t object,uint16_t step,const int16_t in[8],int16_t out[8]);
void cox_project(uint16_t object,const int16_t point[8],uint16_t scale,int16_t out[2]);
/* Window for B6 Z6: P_perp([-1/2,1/2]^6),20 facet pairs with
 * exact a+b*sqrt3 coefficients. q2 doubled Cartesian, each in[-4,4].
 * 0 outside,1 interior,2 boundary (closed). Arithmetic sign compares a^2,3b^2;
 * finite bounds |a|,|b|<=128, squared max49152; no approximation band.
 * Canonical finite patch enumerates Z6 in[-1,1]^6,729 candidates,61 accepted.
 * These are distinct projected points, multiplicity1, no runtime float dedup. */
uint16_t cox_window(const int16_t q2[8]);
/* Window center (shift/4)*P_perp(e1), homothety size/8. Bounds shift[-4,4], size[6,10]. */
uint16_t cox_window_adjust(const int16_t q2[8],int16_t shift,uint16_t size);
void cox_candidate(uint16_t index,int16_t q2[8]);
/* Toy educational scalar LWE, separate from ML-KEM parameters. q5..23,
 * a,s0..q-1,e[-3,3]. Samples use a and(a+1)%q with the same displayed e.
 * Candidates have centered residual <=|e| for BOTH samples, independently
 * permitting noise within that bound. This is not an ML-KEM security demo. */
typedef struct { uint16_t a,s,q;int16_t e; } ToyLwe;
uint16_t toy_b(const ToyLwe *v,uint16_t sample,uint16_t noisy);
uint32_t toy_candidates(const ToyLwe *v);
/* Nearest point in lattice b1=(20,0),b2=(6,18); equivalent b2'=b2+b1.
 * query x,y[-32,32], enumerate i,j[-4,4], stable lexicographic ties.
 * Host checks this search against[-8,8]. Returns squared Euclidean distance. */
uint16_t toy_nearest(int16_t x,int16_t y,uint16_t equivalent,int16_t out[4]);
#endif
