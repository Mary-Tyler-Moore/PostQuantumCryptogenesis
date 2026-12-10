/* Register/command sequence adapted from Krikzz mega-ed-pub
 * 80708bec1c89813458ec02b6b364363addb8269d, edio/everdrive.[ch].
 * Copyright (c) 2026 krikzz, MIT, see third_party/krikzz-LICENSE.txt.
 * No busy-wait: consume one already available byte. TX is at most 47
 * direct stores; physical bus/MCU backpressure remains an N2 live gate. */
#include "everdrive_link.h"
#define DATA (*(volatile uint8_t *)0xA130D1u)
#define STATUS (*(volatile uint16_t *)0xA130D2u)
int everdrive_try_read(uint8_t *byte)
{
 uint16_t s=STATUS;
 if((s&0x8000u) || !(s&0x07ffu))return 0;
 *byte=DATA;return 1;
}
int everdrive_usb_write(const uint8_t *data,uint16_t length)
{
 uint16_t i;
 if(length>41)return 0;
 DATA=0x2b;DATA=0xd4;DATA=0x22;DATA=0xdd;
 DATA=(uint8_t)(length>>8);DATA=(uint8_t)length;
 for(i=0;i<length;i++)DATA=data[i];
 return 1;
}
