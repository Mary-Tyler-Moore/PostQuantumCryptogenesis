#ifndef SCENES_H
#define SCENES_H
#include "plot.h"
#define SCENE_COUNT 5
typedef struct { uint16_t id,step,batches,cleared; } Scene;
void scene_begin(Scene *s,Plot *p,uint16_t id);
/* At most 32 points, one 256-pixel line, or 32 tile clears per step.
 * Demo axes and tick steps have at most 384 pixel writes. */
int scene_step(Scene *s,Plot *p);
void scene_queued(Scene *s,Plot *p,const Upload *q);
#endif
