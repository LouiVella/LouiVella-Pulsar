#include <kamek.hpp>
#include <MarioKartWii/Item/ItemManager.hpp>
#include <MarioKartWii/Item/ItemSlot.hpp>
#include <MarioKartWii/Item/Obj/Bomb.hpp>
#include <MarioKartWii/Item/Obj/ObjProperties.hpp>
#include <MarioKartWii/Kart/KartBody.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <PulsarSystem.hpp>

/*
Item Rain, from Retro Rewind (https://github.com/Retro-Rewind-Team/rr-pulsar, PulsarEngine/Gamemodes/ItemRain/ItemRain.cpp, by ZPL,
as of 2026-12-08). Retro Rewind's code is GPLv3.

It is on when the Race 2 page's Gamemodes setting is Item Rain (Race2Settings.cpp sets PULSAR_ITEMMODERAIN), offline and in friend
rooms. Each console rains items around its own player only: the items are local, no EVENT is sent for them, so nothing new goes over
the network. Item boxes give a mushroom instead of shells, bananas, bob-ombs and fake boxes while it rains. Picking up a lightning,
mega, POW, golden or bullet on the ground is AllItemsCanLand.cpp's.

Left out from Retro Rewind's version: Item Storm (a faster rain) and its Battle Royale mode.
*/

namespace Pulsar {
namespace ItemRain {

//races and battles offline or in a friend room, never time trials, ghost races or Online TT, nor worldwide rooms (where each player's own
//setting would give them more items than the others)
static bool IsItemRainEnabled() {
    const System* system = System::sInstance;
    if(system == nullptr || Racedata::sInstance == nullptr || RKNet::Controller::sInstance == nullptr) return false;
    if(!system->IsContext(PULSAR_ITEMMODERAIN) || system->IsContext(PULSAR_MODE_OTT)) return false;
    switch(RKNet::Controller::sInstance->roomType) {
        case RKNet::ROOMTYPE_NONE:
        case RKNet::ROOMTYPE_FROOM_HOST:
        case RKNet::ROOMTYPE_FROOM_NONHOST:
            break;
        default:
            return false;
    }
    switch(Racedata::sInstance->racesScenario.settings.gamemode) {
        case MODE_GRAND_PRIX:
        case MODE_VS_RACE:
        case MODE_BATTLE:
        case MODE_PRIVATE_VS:
        case MODE_PRIVATE_BATTLE:
            return true;
        default:
            return false;
    }
}

struct SpawnedItem {
    Item::Obj* obj;
    u32 frame;
    u16 eventBitfield; //an obj is reused once it's gone: a different eventBitfield means it's another item now
};

static SpawnedItem spawnedItems[256];
static u32 nextSpawnedItem;
static u32 lastRaceFrame;
static bool spawningRain; //CreateItemDirect is making a rain item (ActivateBobombs)

static const u32 spawnedItemCount = sizeof(spawnedItems) / sizeof(spawnedItems[0]);
static const u32 itemLifetime = 300; //frames before a rain item nobody took disappears
static const u32 framesPerItem = 4; //one item every 4 frames, 15 a second

struct ItemOdds {
    u8 weight;
    ItemObjId item;
};

static const ItemOdds itemOdds[] ={
    {20, OBJ_MUSHROOM},
    {14, OBJ_BANANA},
    {12, OBJ_MEGA_MUSHROOM},
    {10, OBJ_GREEN_SHELL},
    {9, OBJ_STAR},
    {8, OBJ_FAKE_ITEM_BOX},
    {7, OBJ_GOLDEN_MUSHROOM},
    {7, OBJ_RED_SHELL},
    {3, OBJ_BULLET_BILL},
    {3, OBJ_BOBOMB},
    {3, OBJ_POW_BLOCK},
    {3, OBJ_BLUE_SHELL},
    {1, OBJ_LIGHTNING}, //a mushroom for the first 30 seconds
};
static const u32 itemOddsCount = sizeof(itemOdds) / sizeof(itemOdds[0]);

static void ClearSpawnedItems() {
    memset(spawnedItems, 0, sizeof(spawnedItems));
    nextSpawnedItem = 0;
}

static ItemObjId GetOddsItem(u32 idx, bool beforeThirtySeconds) {
    const ItemObjId item = itemOdds[idx].item;
    return item == OBJ_LIGHTNING && beforeThirtySeconds ? OBJ_MUSHROOM : item;
}

static bool HasRoomFor(const Item::ObjHolder& holder) {
    return holder.GetTotalItemCount() < static_cast<int>(holder.capacity2) && holder.bodyCount < holder.capacity;
}

static u32 GetAvailableWeight(const Item::Manager& manager, bool beforeThirtySeconds) {
    u32 weight = 0;
    for(u32 i = 0; i < itemOddsCount; ++i) {
        if(HasRoomFor(manager.itemObjHolders[GetOddsItem(i, beforeThirtySeconds)])) weight += itemOdds[i].weight;
    }
    return weight;
}

static void SpawnItemRain() {
    Item::Manager* manager = Item::Manager::sInstance;
    const Raceinfo* race = Raceinfo::sInstance;
    if(manager == nullptr || race == nullptr || race->timerMgr == nullptr) return;
    if(race->stage < RACESTAGE_RACE || !race->timerMgr->hasRaceStarted) {
        ClearSpawnedItems();
        lastRaceFrame = 0;
        return;
    }
    const u32 frame = race->timerMgr->raceFrameCounter;
    if(frame < lastRaceFrame) ClearSpawnedItems(); //a new race
    lastRaceFrame = frame;
    if(!IsItemRainEnabled()) return;

    //rain items nobody took go away after itemLifetime frames, unless they're held (bitfield78 0xc0)
    for(u32 type = 0; type < 15; ++type) {
        Item::ObjHolder& holder = manager->itemObjHolders[type];
        for(u32 i = 0; i < holder.spawnedCount;) {
            Item::Obj* obj = holder.itemObj[i];
            bool removed = false;
            for(u32 j = 0; j < spawnedItemCount; ++j) {
                SpawnedItem& spawned = spawnedItems[j];
                if(spawned.obj == obj && spawned.eventBitfield == obj->eventBitfield && frame - spawned.frame >= itemLifetime
                    && (obj->bitfield78 & 0xc0) == 0) {
                    obj->DisappearDueToExcess(false);
                    holder.OnObjKillFinish(obj); //takes it out of the holder's list, so the same i is the next obj
                    spawned.obj = nullptr;
                    removed = true;
                    break;
                }
            }
            if(!removed) ++i;
        }
    }
    if(frame % framesPerItem != 0) return;

    //around this console's own (first) player only
    const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
    const u8 playerId = scenario.settings.hudPlayerIds[0];
    if(playerId >= scenario.playerCount || scenario.players[playerId].playerType != PLAYER_REAL_LOCAL) return;
    Kart::Player* kart = Kart::Manager::sInstance->GetKartPlayer(playerId);
    const Mtx34& matrix = kart->pointers.kartBody->kartPhysicsHolder->transforMtx;
    Vec3 facing(matrix.n02, 0.0f, matrix.n22);
    if(facing.x * facing.x + facing.z * facing.z < 0.000001f) return;
    facing.Normalize();
    const float x = facing.x;
    const float z = facing.z;

    //the race timer's own random (each console's; the game only uses it for the timer's random milliseconds)
    Random& random = race->timerMgr->random;
    const Timer& raceTime = race->timerMgr->timers[0];
    const bool beforeThirtySeconds = frame < 1800 || (raceTime.minutes == 0 && raceTime.seconds < 30);
    u32 availableWeight = GetAvailableWeight(*manager, beforeThirtySeconds);
    //every item type is full: the oldest rain item goes to make room
    while(availableWeight == 0) {
        Item::Obj* oldest = nullptr;
        SpawnedItem* oldestSpawn = nullptr;
        for(u32 type = 0; type < 15; ++type) {
            if(type == OBJ_LIGHTNING && beforeThirtySeconds) continue;
            Item::ObjHolder& holder = manager->itemObjHolders[type];
            for(u32 i = 0; i < holder.spawnedCount; ++i) {
                Item::Obj* obj = holder.itemObj[i];
                if((obj->bitfield78 & 0xc0) != 0) continue;
                for(u32 j = 0; j < spawnedItemCount; ++j) {
                    SpawnedItem& spawned = spawnedItems[j];
                    if(spawned.obj == obj && spawned.eventBitfield == obj->eventBitfield
                        && (oldestSpawn == nullptr || spawned.frame < oldestSpawn->frame)) {
                        oldest = obj;
                        oldestSpawn = &spawned;
                    }
                }
            }
        }
        if(oldest == nullptr) return;
        Item::ObjHolder& holder = manager->itemObjHolders[oldest->itemObjId];
        oldest->DisappearDueToExcess(false);
        holder.OnObjKillFinish(oldest);
        oldestSpawn->obj = nullptr;
        availableWeight = GetAvailableWeight(*manager, beforeThirtySeconds);
    }

    u32 roll = random.NextLimited(availableWeight);
    ItemObjId item = OBJ_MUSHROOM;
    for(u32 i = 0; i < itemOddsCount; ++i) {
        const ItemObjId candidate = GetOddsItem(i, beforeThirtySeconds);
        if(!HasRoomFor(manager->itemObjHolders[candidate])) continue;
        if(roll < itemOdds[i].weight) {
            item = candidate;
            break;
        }
        roll -= itemOdds[i].weight;
    }
    Item::ObjHolder& holder = manager->itemObjHolders[item];

    //3000 to 11500 ahead, up to 8000 to either side, 2500 up
    const Vec3& playerPos = kart->GetPosition();
    const float forward = 3000.0f + random.NextFloatLimited(8500.0f);
    const float sideways = random.NextFloatLimited(16000.0f) - 8000.0f;
    Vec3 pos(playerPos.x + x * forward + z * sideways, playerPos.y + 2500.0f, playerPos.z + z * forward - x * sideways);
    Vec3 direction(0.0f, 0.0f, 0.0f);
    const u32 previousCount = holder.spawnedCount;
    spawningRain = true;
    manager->CreateItemDirect(item, &pos, &direction, playerId);
    spawningRain = false;
    if(holder.spawnedCount <= previousCount) return; //nothing was made
    Item::Obj* obj = holder.itemObj[previousCount];
    //Direct spawns are local: do not send an EVENT for an object other consoles do not have
    obj->bitfield7c &= ~0x20;
    spawnedItems[nextSpawnedItem].obj = obj;
    spawnedItems[nextSpawnedItem].frame = frame;
    spawnedItems[nextSpawnedItem].eventBitfield = obj->eventBitfield;
    nextSpawnedItem = (nextSpawnedItem + 1) % spawnedItemCount;
}
static RaceFrameHook spawnItemRainHook(SpawnItemRain);

//CreateItemDirect's call to GenerateItemDirect: a rain item belongs to a random player (so it can hit anyone, its own player included),
//chosen past CreateItemDirect's check that the player is local, and before the bubble and fake box setup; a rain bob-omb is lit at once
static void ActivateBobombs(Item::Manager* manager, ItemObjId item, EGG::Matrix34f* matrix, Vec3* direction, u32 playerId) {
    Item::ObjHolder& holder = manager->itemObjHolders[item];
    const u32 previousCount = holder.spawnedCount;
    if(spawningRain) playerId = Raceinfo::sInstance->timerMgr->random.NextLimited(Racedata::sInstance->racesScenario.playerCount);
    manager->GenerateItemDirect(item, matrix, direction, playerId);
    if(spawningRain && item == OBJ_BOBOMB && holder.spawnedCount > previousCount) {
        Item::ObjBomb* bomb = static_cast<Item::ObjBomb*>(holder.itemObj[previousCount]);
        bomb->ObjExplosion::state = Item::ObjBomb::STATE_MOVING;
        bomb->ObjExplosion::nextState = Item::ObjBomb::STATE_MOVING;
        bomb->ObjExplosion::timer = 0;
        bomb->timer = 240;
        bomb->bitfield78 |= 0x2000000;
        bomb->updatePtmf = Item::ObjProperties::objProperties[OBJ_BOBOMB].updateObjThunkPtmf;
    }
}
kmCall(0x8079a110, ActivateBobombs);

//PlayerRoulette's start, between deciding the player's item (nextItemId) and sending it: while it rains, item boxes give a mushroom
//instead of the items that rain the most (and fill the item holders)
static ItemId ReplaceItemBoxResult(Item::ItemSlotData* slotData, u16 itemBoxType, u8 position, ItemId previousItem, bool isSpecialBox) {
    register Item::PlayerRoulette* roulette;
    asm(mr roulette, r23;);

    if(IsItemRainEnabled()) {
        switch(roulette->nextItemId) {
            case GREEN_SHELL:
            case RED_SHELL:
            case TRIPLE_GREEN_SHELL:
            case TRIPLE_RED_SHELL:
            case BANANA:
            case TRIPLE_BANANA:
            case BOBOMB:
            case BLUE_SHELL:
            case FAKE_ITEM_BOX:
                roulette->nextItemId = MUSHROOM;
                break;
            default:
                break;
        }
    }
    return slotData->DecideRouletteItem(itemBoxType, position, previousItem, isSpecialBox);
}
kmCall(0x807ba1e4, ReplaceItemBoxResult);

}//namespace ItemRain
}//namespace Pulsar
