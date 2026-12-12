#include <kamek.hpp>
#include <MarioKartWii/KMP/KMPManager.hpp>
#include <MarioKartWii/Race/RaceData.hpp>

/*
Custom track crash fixes, ported from a PAL Gecko code. Addresses are PAL, Kamek maps them for the other regions.

1. nw4r::g3d::ScnObj::SetPriorityDrawOpa / SetPriorityDrawXlu skip a null ScnObj (a model its brres doesn't have).
2. nw4r::g3d::ResDic::Get returns null for a missing brres instead of reading through it.
3. Object::LinkSound skips objects that have no sound object.
4. The ice splash model (ice.brres, Effects::Player +0x160) is made on every track, not just in N64 Sherbet Land's slot:
   Effects::Player::Create25CEffect uses it without checking, so a custom track that triggers that effect elsewhere crashed.
   On a track without ice.brres, 1 and 2 let the empty model load.
5. HeyHoShipManager is made when the track has HeyhoBallGBA objects (0xea), not only in GBA Shy Guy Beach's slot.
   SlotProperties.cpp's PreventRSBCrash still skips it when the track has no HeyhoShipGBA.brres.

The Gecko code did 2 by jumping to (return address ^ 0x7e58): that is Get's own "return 0" only when called from
ResDic::operator[], and inside an unrelated destructor when called from ResDic::GetIndex. It did 5 by rewriting part of
ObjectsMgr::CreateAllObjects' loop to note the object in a byte of the code it skips. That rewrite left out the loop's
"lwz r3, 12(r18)", so every object's ObjFlow name came from a wrong entry, and it reset the byte from a register that
can hold 1. Both are done differently here.
*/

namespace Pulsar {
namespace CustomTrackCrashFixes {

//1. The store and blr move into the 2 padding words after each function, behind a null check
kmWrite32(0x8006dd0c, 0x2c030000); //cmpwi r3, 0
kmWrite32(0x8006dd10, 0x41820008); //beq +8 (to the blr)
kmWrite32(0x8006dd14, 0x988300d0); //stb r4, 0xd0(r3)
kmWrite32(0x8006dd18, 0x4e800020); //blr
kmWrite32(0x8006dd3c, 0x2c030000); //cmpwi r3, 0
kmWrite32(0x8006dd40, 0x41820008); //beq +8
kmWrite32(0x8006dd44, 0x988300d1); //stb r4, 0xd1(r3)
kmWrite32(0x8006dd48, 0x4e800020); //blr

//2. A null brres' root dictionary is 0x18 (null + 0x18, ResFile::GetResMdl and the others). Get's frame is already set up here
//(32 bytes, r31 at 28, LR at 36), so this returns null to Get's caller through that frame
asmFunc ResDicGetMissingFile() {
    ASM(
        nofralloc;
        cmpwi r5, 0x18;
        beq nullFile;
        lhz r0, 12(r5); //the instruction this replaces
        blr;
    nullFile:
        li r3, 0;
        lwz r0, 36(r1);
        lwz r31, 28(r1);
        mtlr r0;
        addi r1, r1, 32;
        blr;
    )
}
kmCall(0x8004bea8, ResDicGetMissingFile);

//3. Object::LinkSound(Object* this, u32 soundId) with a null check on this->sound (0x18), on both of its paths (soundId 0 uses
//the object's own, at 0x88). The Gecko code covered the soundId 0 path only
asmFunc ObjectLinkSoundSafe() {
    ASM(
        nofralloc;
        mr r6, r3;
        lwz r3, 0x18(r6);
        cmpwi r3, 0;
        beqlr;
        mr r5, r4;
        cmpwi r4, 0;
        mr r4, r6;
        bne hasId;
        lhz r5, 0x88(r6);
    hasId:
        lwz r12, 0(r3);
        lwz r12, 8(r12);
        mtctr r12;
        bctr;
    )
}
kmBranch(0x808204b8, ObjectLinkSoundSafe);

//4. The check of Effects::Player's "is Sherbet Land" byte (+0x151, set in SlotProperties.cpp) before the ice model
kmWrite32(0x8068e7b0, 0x60000000);
kmWrite32(0x8068e7b4, 0x60000000);

//5. Whether the track has a HeyhoBallGBA object that CreateAllObjects made: like its loop (80826f10), this skips objects whose
//presence flags leave out the count at Racedata+0x27 (1, 2, or 3 and 4)
static bool HasHeyHoBalls() {
    const KMP::Manager* kmp = KMP::Manager::sInstance;
    if(kmp == nullptr || kmp->gobjSection == nullptr || Racedata::sInstance == nullptr) return false;
    const u8 localPlayers = Racedata::sInstance->racesScenario.unknown_0x7;
    const u16 count = kmp->gobjSection->pointCount;
    for(u16 i = 0; i < count; ++i) {
        const GOBJ* gobj = kmp->GetHolder<GOBJ>(i)->raw;
        if(gobj == nullptr || gobj->objID != 0xea) continue;
        const u16 presence = gobj->presenceFlags;
        if(localPlayers == 1 && (presence & 1) == 0) continue;
        if(localPlayers == 2 && (presence & 2) == 0) continue;
        if((localPlayers == 3 || localPlayers == 4) && (presence & 4) == 0) continue;
        return true;
    }
    return false;
}

//replaces "cmpwi r15, 0" (r15 = courseId == GBA Shy Guy Beach) before the manager's allocation: cr0 comes from the track's objects
asmFunc HeyHoShipManagerCheck() {
    ASM(
        nofralloc;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        bl HasHeyHoBalls;
        cmpwi r3, 0;
        lwz r0, 20(r1);
        mtlr r0;
        addi r1, r1, 16;
        blr;
    )
}
kmCall(0x80827a28, HeyHoShipManagerCheck);

}//namespace CustomTrackCrashFixes
}//namespace Pulsar
