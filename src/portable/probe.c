#include "probe.h"
#include <limits.h>
#include <stddef.h>
struct word_probe { uint8_t byte; uint32_t word; };
/* C99 compile-time requirements, including the actual aggregate word offset. */
typedef char byte_is_8[(CHAR_BIT == 8) ? 1 : -1];
typedef char widths[(sizeof(uint8_t)==1 && sizeof(uint16_t)==2 && sizeof(uint32_t)==4) ? 1 : -1];
typedef char aligned_word[(offsetof(struct word_probe, word) % 2 == 0) ? 1 : -1];
unsigned probe_word_alignment(void) { return (unsigned)offsetof(struct word_probe, word); }
int probe_self_test(void)
{
    static const uint8_t expected[8]={0xA5,0xEF,0xCD,0xAB,0x89,0x57,0x13,0x5A};
    uint8_t actual[8]={0xA5,0,0,0,0,0,0,0x5A};
    unsigned i;
    /* Deliberately odd destination. Constants are specified independently above. */
    probe_pack(actual+1, UINT32_C(0x89ABCDEF), UINT16_C(0x1357));
    for(i=0;i<8;i++) if(actual[i]!=expected[i]) return 0;
    return 1;
}
