#ifndef CRYPTOGENESIS_N09_HTTP_H
#define CRYPTOGENESIS_N09_HTTP_H
#include "n03_link.h"
/* Read-only HTTP over the proven fixed40 CRC transport. No crypto commands.
 * HTTP_BEGIN21(total), DATA22(total,offset,payload), META24 -> BE16 length,
 * BE32 generation uptime, BE32 HTTP counter; FETCH23(total,offset) -> bytes.
 * All replies exactly40, chunks<=16. Input/output/state must be disjoint.
 * HTTP input can span frames; frame input expires120VB, HTTP idle1200VB, operation3600VB.
 * Only the most recent exact framed request is replayable without mutation.
 */
#define N09_REQUEST 1536u
#define N09_RESPONSE 768u
#define N09_CAPABILITIES 0x8001u
typedef struct {
 uint8_t input[40],previous[40],reply[40],request[N09_REQUEST],response[N09_RESPONSE];
 uint16_t used,discarded,total,cursor,response_length,read_offset;
 uint8_t cached,receiving,ready;
 uint32_t token,last_id,last_byte,search_start,progress,began,session_at;
 uint32_t completed,errors,http_count,generated_at;
} N09Http;
void n09_init(N09Http *s);
void n09_tick(N09Http *s,uint32_t now);
int n09_byte(N09Http *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40]);
#endif
