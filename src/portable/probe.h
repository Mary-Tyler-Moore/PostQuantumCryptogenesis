#ifndef PROBE_H
#define PROBE_H
#include <stdint.h>
/* Explicit little-endian bytes, no alignment or aliasing requirement on out.
 * Writes exactly six bytes. The input is a 32-bit value, then a 16-bit value. */
void probe_pack(uint8_t *out, uint32_t a, uint16_t b);
int probe_self_test(void);
unsigned probe_word_alignment(void);
#endif
