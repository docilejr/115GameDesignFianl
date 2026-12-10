#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "KWGameInstance.generated.h"

class AStaticMeshActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKWPowerRestored);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKWFuseRepaired, AStaticMeshActor*, FuseBox);

UCLASS()
class UKWGameInstance : public UGameInstance
{
    GENERATED_BODY()

public:
    virtual void Init() override;
    virtual void Shutdown() override;
    virtual AGameModeBase* CreateGameModeForURL(FURL InURL) override;

    UPROPERTY(BlueprintAssignable, Category = "Objectives")
    FKWPowerRestored OnPowerRestored;

    // Fires once for each fuse box as soon as its repair completes (before OnPowerRestored).
    UPROPERTY(BlueprintAssignable, Category = "Objectives")
    FKWFuseRepaired OnFuseRepaired;

    float GetVolume() const { return Volume; }
    void SetVolume(float Value);
    void ApplyVolume(UWorld* World) const;
    void SaveVolume();

    // Each new game instance shows the title. Only an explicit restart skips it once.
    bool bRestarting = false;

private:
    float Volume = 1.f;
    bool bVolumeDirty = false;
};
