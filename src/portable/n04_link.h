#ifndef CRYPTOGENESIS_N04_LINK_H
#define CRYPTOGENESIS_N04_LINK_H
#include "n03_link.h"
#include "keygen.h"
/* N4 extends fixed40 CRC framing. Caller-owned aligned state/output disjoint.
 * See host/n04_keys.py; disposable named fixtures or resident fresh keys.
 * Sensitive seed requests are not cached. No portable SGDK dependencies. */
#define N04_CAPABILITIES 0x7fe2u
typedef struct {
 uint8_t input[40],previous[40],reply[40];
 uint8_t seeds[64],ek[800],dk[1632];
 KeygenWorkspace workspace;
 uint8_t used,cached,chunk,active,ready,kind,expired,last_command,last_status;
 uint8_t policy,job,seed_cursor,selftest;
 uint16_t total,cursor,discarded,free_heap,stack;
 uint32_t token,last_id,last_byte,search_start,progress,session_at;
 uint32_t completed,errors,rx,tx_rejects,pad_edges;
 uint32_t handle,serial,executed,keygen_vb;
} N04Link;
void n04_init(N04Link *s);
void n04_tick(N04Link *s,uint32_t now);
int n04_byte(N04Link *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40]);
/* Adapter calls only after queued ACK is sent. Returns1 iff work executed. */
int n04_compute(N04Link *s,uint32_t (*clock_vb)(void));
#endif
