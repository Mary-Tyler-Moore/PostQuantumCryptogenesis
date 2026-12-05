#include "probe.h"
void probe_pack(uint8_t *out, uint32_t a, uint16_t b)
{
    out[0]=(uint8_t)a; out[1]=(uint8_t)(a >> 8);
    out[2]=(uint8_t)(a >> 16); out[3]=(uint8_t)(a >> 24);
    out[4]=(uint8_t)b; out[5]=(uint8_t)(b >> 8);
}
