#ifndef WEB_VIDEO_H
#define WEB_VIDEO_H
#include "web_http.h"
#include "plot.h"
/* Snapshot the exact confirmed numeric pose. Rendering never advances it.
 * 32 edges per main-loop pass; DMA owns a separate immutable Upload snapshot. */
typedef struct {
 const N10Pattern *pattern;
 Plot drawing;
 int16_t xy[64][2];
 uint8_t edge[192][2];
 uint16_t scene,points,edges,selected,angle,plane,visible,work,phase;
 uint32_t revision;
} N10Video;
void n10_video_begin(N10Video *v,const N10Http *s);
int n10_video_step(N10Video *v,Plot *surface);
#endif
