#include <stdio.h>
#include "probe.h"
int main(void)
{
    int ok=probe_self_test();
    printf("M0-PACK-1: %s, 8 bytes including guards, word offset %u\n",ok ? "PASS" : "FAIL",probe_word_alignment());
    return ok ? 0 : 1;
}
