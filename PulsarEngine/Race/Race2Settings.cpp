#include <kamek.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <MarioKartWii/Kart/KartStatus.hpp>
#include <MarioKartWii/Kart/KartMovement.hpp>
#include <MarioKartWii/Effect/PlayerEffects.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/Item/ItemManager.hpp>
#include <MarioKartWii/Item/ItemSlot.hpp>

namespace Pulsar {
namespace Race {

void ApplyRace2Settings() {
    // Gamemode Scroller Logic
    System* system = System::sInstance;
    if(system) {
        // Clear gamemode flags
        system->context2 &= ~((1 << PULSAR_ITEMMODERAIN));
        
        u8 gamemodeValue = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE2, SETTINGRACE2_SCROLL_GAMEMODES);
        
        switch(gamemodeValue) {
            case RACE2SETTING_GAMEMODE_ITEMRAIN:
                system->context2 |= (1 << PULSAR_ITEMMODERAIN);
                break;
            case RACE2SETTING_GAMEMODE_DISABLED:
            default:
                // No gamemode active
                break;
        }
    }
}

static RaceLoadHook ApplyRace2SettingsHook(ApplyRace2Settings);

}//namespace Race
}//namespace Pulsar