#include <MarioKartWii/System/Identifiers.hpp>
#include <PulsarSystem.hpp>

namespace Item {
class Obj;
}

namespace Pulsar {
namespace ItemRain {

inline bool IsItemRainEnabled() {
    const System* system = System::sInstance;
    const GameMode mode = Racedata::sInstance->racesScenario.settings.gamemode;
    return mode != MODE_TIME_TRIAL && mode != MODE_GHOST_RACE && !system->IsContext(PULSAR_MODE_OTT) && (system->IsContext(PULSAR_ITEMMODERAIN));
}

}  // namespace ItemRain
}  // namespace Pulsar
