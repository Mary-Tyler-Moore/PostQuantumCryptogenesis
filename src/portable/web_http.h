#ifndef CRYPTOGENESIS_WEB_HTTP_H
#define CRYPTOGENESIS_WEB_HTTP_H
#include "n03_link.h"
#include "n10_geometry.h"
#include "n10_gallery.h"
#include "n10_pattern.h"
#include "web_lab.h"
/* Read-only HTTP over the proven fixed40 CRC transport. No crypto commands.
 * HTTP_BEGIN21(total), DATA22(total,offset,payload), META24 -> BE16 length,
 * BE32 generation uptime, BE32 HTTP counter; FETCH23(total,offset) -> bytes.
 * All replies exactly40, chunks<=16. Input/output/state must be disjoint.
 * HTTP input can span frames; frame input expires120VB, HTTP idle1200VB, operation3600VB.
 * Only the most recent exact framed request is replayable without mutation.
 * GEOMETRY31(advance,plane), each 0/1; planes 0=X-W, 1=X-Y.
 * Returns five chunks: 64 coordinate bytes then 16 metadata bytes.
 * BACKWARD34(plane) preserves that80-byte layout.
 * GALLERY32(scene,sides): fixed656/480/112 bytes for scenes1/2/3.
 * ORBIT33(direction):0 hold,1 forward,2 backward;16-byte gallery header.
 * WIREFRAME35(scene4/5,plane): full M2 pose and fixed edges.
 * WIREFRAME_POSE36(scene4/5,direction0/1/2,plane): header and xy only.
 * SELECT37(scene1/2/3,edges0/1,sides): activate cached scene on CRT.
 * Gallery coordinates/connectivity are immutable for a given scene/sides;
 * orbit steps return only confirmed step and selected vertex ID.
 */
#define N10_REQUEST 1536u
#define N10_RESPONSE 768u
#define N10_CAPABILITIES 0xc801u
typedef struct {
 uint16_t video_scene,video_edges;
 uint32_t video_revision;
 uint8_t lab_active;
 union { struct { N10Pattern pattern;N10Geometry geometry;N10Gallery gallery; } g; WebLab lab; } store;
 uint8_t input[40],previous[40],reply[40],request[N10_REQUEST],response[N10_RESPONSE];
 uint16_t used,discarded,total,cursor,response_length,read_offset;
 uint8_t cached,receiving,ready;
 uint32_t token,last_id,last_byte,search_start,progress,began,session_at;
 uint32_t completed,errors,http_count,generated_at;
} N10Http;
void n10_init(N10Http *s);
void n10_tick(N10Http *s,uint32_t now);
int n10_byte(N10Http *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40]);
#endif
