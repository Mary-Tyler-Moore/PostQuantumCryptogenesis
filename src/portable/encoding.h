#ifndef CRYPTOGENESIS_ENCODING_H
#define CRYPTOGENESIS_ENCODING_H
#include <stdint.h>
/* Shared ByteEncode_12 primitive for a pair of canonical 12-bit residues.
 * Byte output is disjoint from inputs. Explicit little-endian bit packing. */
void encode12_pair(uint8_t out[3],uint16_t a,uint16_t b);
#endif
