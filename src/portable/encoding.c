#include "encoding.h"
void encode12_pair(uint8_t out[3],uint16_t a,uint16_t b)
{
    out[0]=(uint8_t)a;out[1]=(uint8_t)((a>>8)|((b&15u)<<4));out[2]=(uint8_t)(b>>4);
}
