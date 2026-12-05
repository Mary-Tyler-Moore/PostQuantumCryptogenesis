#include "portable/probe.h"
#include <genesis.h>
#include "build_id.h"
static const u16 masks[8]={BUTTON_UP,BUTTON_DOWN,BUTTON_LEFT,BUTTON_RIGHT,BUTTON_A,BUTTON_B,BUTTON_C,BUTTON_START};
static const char *names[8]={"UP   ","DOWN ","LEFT ","RIGHT","A    ","B    ","C    ","START"};
int main(bool hardReset)
{
    u16 old=0, seenDown=0, seenUp=0, state, changed, i;
    (void)hardReset;
    VDP_setScreenWidth320(); VDP_setScreenHeight224();
    JOY_setSupport(PORT_1,JOY_SUPPORT_3BTN);
    VDP_drawText("Cryptogenesis",2,1);
    VDP_drawText("M0 BUILD " BUILD_ID,2,3);
    VDP_drawText("NTSC / 320 x 224 / PAD 1",2,4);
    VDP_drawText(probe_self_test() ? "M0-PACK-1: PASS" : "M0-PACK-1: FAIL",2,6);
    VDP_drawText("LE: EF CD AB 89 57 13",2,7);
    VDP_drawText(probe_word_alignment()==2 ? "WORD OFFSET: 2 / BYTE: 8" : "WORD OFFSET: UNEXPECTED",2,8);
    VDP_drawText("CONTROL  NOW   PRESS RELEASE",2,10);
    VDP_drawText("Test each button, then release.",2,21);
    VDP_drawText("PRESS / RELEASE retain evidence.",2,22);
    VDP_drawText("Diagnostic only. No cryptography.",2,25);
    for(i=0;i<8;i++) VDP_drawText(names[i],2,11+i);
    while(TRUE) {
        SYS_doVBlankProcess();
        state=JOY_readJoypad(JOY_1)&0xFF;
        changed=state^old;
        seenDown|=changed&state; seenUp|=changed&old;
        if(changed || !seenDown) for(i=0;i<8;i++) {
            VDP_drawText((state&masks[i]) ? "DOWN" : "UP  ",11,11+i);
            VDP_drawText((seenDown&masks[i]) ? "YES" : "---",17,11+i);
            VDP_drawText((seenUp&masks[i]) ? "YES" : "---",23,11+i);
        }
        old=state;
    }
    return 0;
}
