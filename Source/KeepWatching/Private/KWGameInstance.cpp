#include "KWGameInstance.h"
#include "KWPlayerController.h"
#include "AudioDevice.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
    const TCHAR* VolumeSection = TEXT("KeepWatching.Audio");
    const TCHAR* VolumeKey = TEXT("MasterVolume");
}

void UKWGameInstance::Init()
{
    Super::Init();
    GConfig->GetFloat(VolumeSection, VolumeKey, Volume, GGameUserSettingsIni);
    Volume = FMath::Clamp(Volume, 0.f, 1.f);
}

void UKWGameInstance::Shutdown()
{
    SaveVolume();
    Super::Shutdown();
}

AGameModeBase* UKWGameInstance::CreateGameModeForURL(FURL InURL)
{
    // Keep the map's Blueprint game mode, pawn and HUD. Install the local input/menu
    // controller before Login spawns the stock controller used by this project.
    AGameModeBase* Mode = Super::CreateGameModeForURL(InURL);
    if (Mode && Mode->PlayerControllerClass == APlayerController::StaticClass())
    {
        Mode->PlayerControllerClass = AKWPlayerController::StaticClass();
    }
    return Mode;
}

void UKWGameInstance::SetVolume(float Value)
{
    Volume = FMath::Clamp(Value, 0.f, 1.f);
    bVolumeDirty = true;
    ApplyVolume(GetWorld());
}

void UKWGameInstance::ApplyVolume(UWorld* World) const
{
    if (FAudioDevice* Device = World ? World->GetAudioDevice() : nullptr)
    {
        Device->SetTransientMasterVolume(Volume);
    }
}

void UKWGameInstance::SaveVolume()
{
    if (bVolumeDirty)
    {
        GConfig->SetFloat(VolumeSection, VolumeKey, Volume, GGameUserSettingsIni);
        GConfig->Flush(false, GGameUserSettingsIni);
        bVolumeDirty = false;
    }
}
