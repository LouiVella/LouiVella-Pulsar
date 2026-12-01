#include <DistributionMisc.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <Settings/UI/SettingsPanel.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/Kart/KartValues.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <core/rvl/OS/OS.hpp>
#include <runtimeWrite.hpp>

u32 FPSPatchHook = 0;
u32 ItemRainOnlineFixHook = 0;

// ItemRain Mode variables
u16 U16_ITEMRAIN = 0;
