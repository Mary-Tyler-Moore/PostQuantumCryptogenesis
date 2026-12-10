#ifndef CRYPTOGENESIS_N02_PROBE_H
#define CRYPTOGENESIS_N02_PROBE_H
#include <stdint.h>
#include <stddef.h>
/* Temporary N2 diagnostic only, not the N3 wire protocol.
 * Request: 4E 32 command length payload[0..24]. Response: 4E 32 command
 * status length counterBE32 uptimeVB_BE32 payload. Length excludes metadata.
 * Commands 1 PING, 2 ECHO, 3 VERSION, 4 COUNTER, 5 UPTIME, 6 MULTIPLY.
 * Status 0 OK, 1 malformed command/length. No checksum or resync guarantee.
 * Caller owns state and output[41], disjoint. Time is uint32 VBlanks;
 * partial requests expire after 1800 VB without progress (30s NTSC).
 * Signed operands are BE16 two's complement, result BE32 two's complement.
 */
#define N02_MAX 24
#define N02_RESPONSE 41
#define N02_DEADLINE 1800u
typedef struct {
 uint8_t bytes[28],used;
 uint32_t last_byte,completed,errors,rx,tx;
 uint8_t last_command,last_status;
 int32_t product;
} N02Probe;
void n02_init(N02Probe *p);
void n02_expire(N02Probe *p,uint32_t now);
size_t n02_byte(N02Probe *p,uint8_t byte,uint32_t now,const char *build,uint8_t out[N02_RESPONSE]);
#endif
