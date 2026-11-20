#pragma once

#include <cstdint>

namespace HyoutaUtils {
struct Logger;
}
namespace SenLib::ModLoad {
struct LoadedModsData;
}

namespace SenLib::Sen2 {
enum class GameVersion {
    Japanese,
    English,
};

struct PatchExecData {
    HyoutaUtils::Logger* Logger;
    char* TextRegion;
    GameVersion Version;
    char* Codespace;
    char* CodespaceEnd;
};

inline char* GetCodeAddressJpEn(GameVersion version,
                                char* textRegion,
                                uint32_t addressJp,
                                uint32_t addressEn) {
    return textRegion
           + (version == GameVersion::Japanese ? (addressJp - 0x401000u) : (addressEn - 0x401000u));
}

void DeglobalizeMutexes(PatchExecData& execData);
void FixGogGalaxy(PatchExecData& execData);
void AddSenPatcherVersionToTitle(PatchExecData& execData,
                                 const SenLib::ModLoad::LoadedModsData& loadedModsData,
                                 bool assetFixCreatingFailed);
void AddCS2ToTitleBar(PatchExecData& execData);
void DisableCrashReporter(PatchExecData& execData);
void PatchTurboMode(PatchExecData& execData,
                    bool removeAutoSkip,
                    bool makeToggle,
                    bool adjustTimersForTurbo);
void PatchMusicFadeTiming(PatchExecData& execData, uint32_t divisor);
void PatchMusicQueueingOnSoundThreadSide(PatchExecData& execData);
void PatchDisableMouseCapture(PatchExecData& execData);
void PatchShowMouseCursor(PatchExecData& execData);
void PatchDisablePauseOnFocusLoss(PatchExecData& execData);
void PatchRemoveDebugLeftovers(PatchExecData& execData);
void PatchLanguageAppropriateVoiceTables(PatchExecData& execData);
void PatchFixControllerMappings(PatchExecData& execData);
void PatchFixArtsSupportCutin(PatchExecData& execData);
void PatchForce0Kerning(PatchExecData& execData);
void PatchAddNullCheckBattleScopeCrashMaybe(PatchExecData& execData);
void PatchForceXInput(PatchExecData& execData);
void PatchAddCameraSensitivity(PatchExecData& execData, int sensitivity);

void PatchFieldCamera(PatchExecData& execData, bool adjustTimersForTurbo);
void PatchBattleCamera(PatchExecData& execData,
                       bool disableBattleCameraIdleRotation,
                       bool disableBattleCameraTiltReset,
                       float defaultCameraTiltDeg,
                       float pointerSpeedFactor1,
                       float pointerSpeedFactor2,
                       bool adjustTimersForTurbo);
void PatchMapControls(PatchExecData& execData,
                      bool invertMapCameraYAxis,
                      float mapCameraMinTiltDeg,
                      float defaultMapZoomLevel,
                      bool useFreeCursorOnWorldMap,
                      float worldMapCursorSpeed,
                      bool holdShiftToMoveFasterOnWorldMap,
                      bool adjustTimersForTurbo);
void PatchFishing(PatchExecData& execData, bool adjustTimersForTurbo);
void PatchHorseRiding(PatchExecData& execData, float maxCameraDistance);
void PatchBikeRiding(PatchExecData& execData, int disableCameraAutoCentering);
void PatchStopCameraOnFocusLoss(PatchExecData& execData);
void PatchSelectSepithMassWhenOpeningExchange(PatchExecData& execData);
} // namespace SenLib::Sen2
