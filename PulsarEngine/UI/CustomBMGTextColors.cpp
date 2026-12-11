// CustomBMGTextColors - custom BMG text colors (by Sandre)
// Usage in BMG: \c{0x41}text\c{off}. Ids 0x00-0x40 are the game's own and are not modified.
#include <kamek.hpp>
 
// ADD COLORS HERE: one {R, G, B} row each (0-255). Id = 0x41 + row index; valid ids: 0x41-0xFFFF.
// The row count updates automatically, no constant to change.
// The colors below are just a preset: edit, replace or remove any of them freely.
extern "C" {
const u8 sPulTextColors[][3] = {
    {46,  80,  144}, // 0x49 yinmnblue
};
const u32 sPulTextColorCount = sizeof(sPulTextColors) / 3;
}
 
asmFunc PulSetTextColor() {
    ASM(
        nofralloc;
    addi r4, r31, -0x41;
    lis r3, sPulTextColorCount@ha;
    lwz r0, sPulTextColorCount@l(r3);
    cmplw r4, r0;
    bge- white;
    mulli r4, r4, 3;
    lis r3, sPulTextColors@ha;
    addi r3, r3, sPulTextColors@l;
    add r3, r3, r4;
    lbz r0, 0(r3);
    stb r0, 28(r1);
    lbz r0, 1(r3);
    stb r0, 29(r1);
    lbz r0, 2(r3);
    stb r0, 30(r1);
    blr;
white:
    li r0, 255;
    stb r0, 28(r1);
    stb r0, 29(r1);
    stb r0, 30(r1);
    blr;
    )
}
kmCall(0x805cfb94, PulSetTextColor);
kmWrite32(0x805cfb98, 0x60000000);
kmWrite32(0x805cfb9c, 0x60000000);
kmWrite32(0x805cfba0, 0x60000000);