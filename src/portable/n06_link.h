#ifndef CRYPTOGENESIS_N06_LINK_H
#define CRYPTOGENESIS_N06_LINK_H
#include "n03_link.h"
#include "kem.h"
/* N4 extends fixed40 CRC framing. Caller-owned aligned state/output disjoint.
 * See host/n06_keys.py; disposable named fixtures or resident fresh keys.
 * Sensitive seed requests are not cached. No portable SGDK dependencies. */
#define N06_CAPABILITIES 0xfff2u
typedef struct {
 uint8_t input[40],previous[40],reply[40];
 uint8_t seeds[64],ek[800],dk[1632];
 union { KeygenWorkspace keygen; KemWorkspace kem; } workspace;
 uint8_t ciphertext[768],secret[32],message[32];
 int32_t product;
 uint8_t loaded,operation,api_status;uint32_t kem_vb,kem_executed;
 uint8_t used,cached,chunk,active,ready,kind,expired,last_command,last_status;
 uint8_t policy,job,seed_cursor,selftest;
 uint16_t total,cursor,discarded,free_heap,stack;
 uint32_t token,last_id,last_byte,search_start,progress,session_at;
 uint32_t completed,errors,rx,tx_rejects,pad_edges;
 uint32_t handle,serial,executed,keygen_vb;
} N06Link;
void n06_init(N06Link *s);
void n06_tick(N06Link *s,uint32_t now);
int n06_byte(N06Link *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40]);
/* Adapter calls only after queued ACK is sent. Returns1 iff work executed. */
int n06_compute(N06Link *s,uint32_t (*clock_vb)(void));
#endif
