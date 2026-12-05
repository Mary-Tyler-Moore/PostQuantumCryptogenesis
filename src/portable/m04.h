#ifndef CRYPTOGENESIS_M04_H
#define CRYPTOGENESIS_M04_H
#include "sampling.h"
/* Public, deterministic lab data only. Caller owns all scratch and outputs. */
typedef struct { Sponge sponge;NttWorkspace ntt;uint8_t bytes[400]; } M04Workspace;
typedef struct { uint16_t primitive,fixture,comparisons; } M04Result;
void m04_suite(M04Result *result,M04Workspace *ws,PolyVector *data,Polynomial *out);
#endif
