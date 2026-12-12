#include <kamek.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/System/Random.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Section/SectionParams.hpp>
#include <SlotExpansion/CupsConfig.hpp>

/*
Battle cups, ported from Retro Rewind's battle expansion (SlotExpansion/BattleExpansion.cpp there). Addresses are PAL.

The config's last cups are battle cups when all 4 of their tracks use a battle arena's slot (0x20 to 0x29, the Pack Creator
offers them as slots). With some, offline and friend room battles go through the cup and course selects of races, which show
only the battle cups (CupsConfig.cpp), instead of the game's battle cup and stage selects, and a battle cup's track loads
from Race/Course like any other track (SlotExpansion.cpp). Worldwide and regional battles keep the game's arenas.

Retro Rewind patches these places unconditionally; here each one checks for battle cups first, so a config without them works
exactly as before. Left out: the award ceremony skip, the regional battle parts, and the friend room VS voting to battle voting
section change (nothing in this source asks for VS voting in a battle). Added: Random and In Order offline battles use the
battle cups too (vanilla's arena lists would load the wrong track), and the friend room battle voting sections are told apart
from the worldwide ones, which share their code.
*/

namespace Pulsar {
namespace BattleExpansion {

static bool UseCupSelect() {
    return CupsConfig::sInstance->IsBattleView();
}

//Sections 0x62, 0x63, 0x66 and 0x67 have the cup and course selects when the pack has battle cups (see their pages below)
static bool IsFroomBattleVoting() {
    if(!CupsConfig::sInstance->HasBattleCups()) return false;
    const SectionId id = SectionMgr::sInstance->curSection->sectionId;
    return id == SECTION_P1_WIFI_FROOM_BALLOON_VOTING || id == SECTION_P1_WIFI_FROOM_COIN_VOTING
        || id == SECTION_P2_WIFI_FROOM_BALLOON_VOTING || id == SECTION_P2_WIFI_FROOM_COIN_VOTING;
}

//Offline: the battle intro instead of the VS one (CourseSelectNextSection below), and the course select between battles
static void LoadBattleSections() {
    SectionMgr* sectionMgr = SectionMgr::sInstance;
    if(sectionMgr == nullptr || !CupsConfig::sInstance->IsBattleView()) return;
    if(sectionMgr->nextSectionId == SECTION_VS_RACE_INTRO && Racedata::sInstance->menusScenario.settings.gamemode == MODE_BATTLE) {
        sectionMgr->nextSectionId = SECTION_BALLOON_BATTLE_INTRO;
    }
    else if(sectionMgr->nextSectionId == SECTION_SINGLE_P_BT_NEXT_BATTLE) sectionMgr->nextSectionId = SECTION_SINGLE_P_VS_NEXT_RACE;
}
static PageLoadHook BattleSections(LoadBattleSections);

//Pages::DriftSelect::OnButtonClick and Pages::MultiDriftSelect::OnButtonClick, after the battle check: replaces "bne" to the
//cup select's path (page 0x6e), 0x14 bytes after the battle cup select's (page 0x78), which comes next
asmFunc DriftSelectNextPage() {
    ASM(
        nofralloc;
        bne cupSelect;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        bl UseCupSelect;
        lwz r0, 20(r1);
        mtlr r0;
        addi r1, r1, 16;
        cmpwi r3, 0;
        beqlr;
    cupSelect:
        mflr r12;
        addi r12, r12, 0x14;
        mtlr r12;
        blr;
    )
}
kmCall(0x8084e674, DriftSelectNextPage);
kmCall(0x8084b7b0, DriftSelectNextPage);

//Pages::CourseSelect::LoadNextPage, offline, after the VS check (r0 = mode): replaces "beq" to the start of a VS race, 0x18 bytes
//further, which battles now use too. It changes to section 0x1a (the battle intro, see LoadBattleSections) and sets the VS
//tracks, which In Order battles use (VSRaceOrderedFix in SlotExpansion.cpp)
asmFunc CourseSelectNextSection() {
    ASM(
        nofralloc;
        beq race;
        cmpwi r0, MODE_BATTLE;
        bnelr;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        bl UseCupSelect;
        lwz r0, 20(r1);
        mtlr r0;
        addi r1, r1, 16;
        cmpwi r3, 0;
        beqlr;
    race:
        mflr r12;
        addi r12, r12, 0x18;
        mtlr r12;
        blr;
    )
}
kmCall(0x808409ec, CourseSelectNextSection);

//Offline battles with the stage on Random: Pages::DriftSelect and MultiDriftSelect start them on battleArenas[0]. Like VS's
//random tracks: every battle track once, in a random order (at most 32)
static void RandomizeBattle(SectionParams* params) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    if(!cupsConfig->IsBattleView()) {
        params->RandomizeBattleArenas();
        return;
    }
    Random random;
    const u32 count = cupsConfig->GetBattleTrackCount();
    const u32 limit = count < 32 ? count : 32;
    const PulsarId first = cupsConfig->GetFirstBattleTrack();
    for(u32 i = 0; i < limit; ++i) {
        CourseId id;
        bool isRepeat;
        do {
            id = static_cast<CourseId>(first + random.NextLimited(count));
            isRepeat = false;
            for(u32 j = 0; j < i; ++j) if(params->vsTracks[j] == id) isRepeat = true;
        } while(isRepeat);
        params->vsTracks[i] = id;
    }
    params->vsRaceLimit = limit;
    cupsConfig->SetWinning(static_cast<PulsarId>(params->vsTracks[0]));
    params->battleArenas[0] = cupsConfig->GetCorrectTrackSlot();
}
kmCall(0x8084e58c, RandomizeBattle);
kmCall(0x8084b73c, RandomizeBattle);

//The next offline battle with the stage on Random or In Order: replaces the call to the function that returns
//battleArenas[battle % 10]
static CourseId GetNextBattle(u32 battleIdx) {
    SectionParams* params = SectionMgr::sInstance->sectionParams;
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    if(!cupsConfig->IsBattleView()) return params->battleArenas[battleIdx % 10];
    const u32 limit = params->vsRaceLimit;
    PulsarId id = PULSARID_NONE;
    if(limit != 0 && limit <= 32) id = static_cast<PulsarId>(params->vsTracks[battleIdx % limit]);
    if(!cupsConfig->IsBattleTrack(id)) id = cupsConfig->RandomizeTrack();
    cupsConfig->SetWinning(id);
    return cupsConfig->GetCorrectTrackSlot();
}
kmCall(0x8085af30, GetNextBattle);

//Section::CreateSectionPages, friend room balloon and coin battle voting (sections 0x62, 0x63, 0x66 and 0x67): with battle cups,
//the cup and course selects (pages 0x6e, 0x6f) instead of the battle cup and stage selects (0x78, 0x79). These replace the
//"li r4, 0x78" and "li r4, 0x79" before each page's creation, r3 is the section
static PageId GetVotingCupSelect() {
    return CupsConfig::sInstance->HasBattleCups() ? PAGE_CUP_SELECT : PAGE_BATTLE_CUP_SELECT;
}

static PageId GetVotingCourseSelect() {
    return CupsConfig::sInstance->HasBattleCups() ? PAGE_COURSE_SELECT : PAGE_BATTLE_STAGE_SELECT;
}

asmFunc VotingCupSelectPage() {
    ASM(
        nofralloc;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        stw r3, 8(r1);
        bl GetVotingCupSelect;
        mr r4, r3;
        lwz r3, 8(r1);
        lwz r0, 20(r1);
        mtlr r0;
        addi r1, r1, 16;
        blr;
    )
}

asmFunc VotingCourseSelectPage() {
    ASM(
        nofralloc;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        stw r3, 8(r1);
        bl GetVotingCourseSelect;
        mr r4, r3;
        lwz r3, 8(r1);
        lwz r0, 20(r1);
        mtlr r0;
        addi r1, r1, 16;
        blr;
    )
}
kmCall(0x8062e938, VotingCupSelectPage); //0x62
kmCall(0x8062e944, VotingCourseSelectPage);
kmCall(0x8062e9c8, VotingCupSelectPage); //0x63
kmCall(0x8062e9d4, VotingCourseSelectPage);
kmCall(0x8062eb78, VotingCupSelectPage); //0x66
kmCall(0x8062eb84, VotingCourseSelectPage);
kmCall(0x8062ec08, VotingCupSelectPage); //0x67
kmCall(0x8062ec14, VotingCourseSelectPage);

//The battle case of these 3 switches on the section is shared by the worldwide (0x59, 0x5f) and friend room battle votings

//Pages::SELECTStageMgr::OnActivate: replaces "li r3, 0x78", the battle case's first instruction. In those friend room
//sections, this goes to the VS case instead (0x1c0 bytes before the return address), which uses r4 = SectionMgr::sInstance
asmFunc StageMgrActivateBattle() {
    ASM(
        nofralloc;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        stw r4, 8(r1);
        bl IsFroomBattleVoting;
        lwz r4, 8(r1);
        lwz r0, 20(r1);
        mtlr r0;
        addi r1, r1, 16;
        cmpwi r3, 0;
        li r3, PAGE_BATTLE_CUP_SELECT;
        beqlr;
        mflr r12;
        subi r12, r12, 0x1c0;
        mtlr r12;
        blr;
    )
}
kmCall(0x806501d8, StageMgrActivateBattle);

//Pages::SELECTStageMgr::OnResume: replaces "li r4, 0x78", the page shown again
static PageId GetResumedPage() {
    return IsFroomBattleVoting() ? PAGE_CUP_SELECT : PAGE_BATTLE_CUP_SELECT;
}

asmFunc StageMgrResumeBattle() {
    ASM(
        nofralloc;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        bl GetResumedPage;
        mr r4, r3;
        lwz r0, 20(r1);
        mtlr r0;
        addi r1, r1, 16;
        blr;
    )
}
kmCall(0x806509b8, StageMgrResumeBattle);

//Pages::Vote::OnInit: replaces "li r0, 1", stored next as the page's battle flag (r3 is the page). In those friend room
//sections it votes like VS, which also fixes its random votes
static u32 GetVoteBattleFlag() {
    return !IsFroomBattleVoting();
}

asmFunc VoteInitBattle() {
    ASM(
        nofralloc;
        mflr r0;
        stwu r1, -16(r1);
        stw r0, 20(r1);
        stw r3, 8(r1);
        bl GetVoteBattleFlag;
        lwz r12, 20(r1);
        mtlr r12;
        mr r0, r3;
        lwz r3, 8(r1);
        addi r1, r1, 16;
        blr;
    )
}
kmCall(0x80643218, VoteInitBattle);

//GMDataOnlineCoinBattle::Update: returns when the pointer it reads from (r6) isn't valid, through Update's own frame
//(32 bytes, LR at 36, r28 to r31 at 16 to 28). Replaces "lwz r5, 0x20b8(r6)"
asmFunc CoinBattleEarlyOutIfInvalid() {
    ASM(
        nofralloc;
        lis r12, 0x8000;
        cmplw r6, r12;
        bge valid;
        lwz r0, 0x24(r1);
        mtlr r0;
        lwz r31, 0x1c(r1);
        lwz r30, 0x18(r1);
        lwz r29, 0x14(r1);
        lwz r28, 0x10(r1);
        addi r1, r1, 0x20;
        blr;
    valid:
        lwz r5, 0x20b8(r6);
        blr;
    )
}
kmCall(0x8053d47c, CoinBattleEarlyOutIfInvalid);

}//namespace BattleExpansion
}//namespace Pulsar
