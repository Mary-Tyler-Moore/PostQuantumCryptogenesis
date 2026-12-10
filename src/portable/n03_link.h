#ifndef CRYPTOGENESIS_N03_LINK_H
#define CRYPTOGENESIS_N03_LINK_H
#include <stdint.h>
#include <stddef.h>
/* Version1 fixed40, BE integers, payload16; CRC16/IBM-3740 bytes0..37.
 * See tests/n03_golden.json and host/n03_link.py. C99, caller-owned state;
 * state and input/output disjoint. n03_byte consumes one available byte;
 * never waits for input. Time unit uint32 VBlanks, wrap-safe subtraction.
 * Disposable patterns only. Coefficient/key interfaces deliberately absent. */
#define N03_FRAME 40
#define N03_CHUNK 16
#define N03_OBJECT 1632
#define N03_PARSE_VB 120u
#define N03_OBJECT_VB 18000u
#define N03_SESSION_VB 36000u
typedef struct {
 uint8_t input[40],previous[40],reply[40],object[1632];
 uint8_t used,cached,chunk,active,ready,kind,expired,last_command,last_status;
 uint16_t total,cursor,discarded,free_heap,stack;
 uint32_t token,last_id,last_byte,search_start,progress,session_at;
 uint32_t completed,errors,rx,tx_rejects,pad_edges;
} N03Link;
uint16_t n03_crc(const uint8_t *data,size_t length);
uint8_t n03_pattern(uint8_t kind,uint16_t offset);
void n03_init(N03Link *s);
void n03_tick(N03Link *s,uint32_t now);
/* Returns 1 iff one full reply has been written; output exactly40 bytes. */
int n03_byte(N03Link *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40]);
#endif
