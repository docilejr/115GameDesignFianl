#pragma once

#include "Components/ActorComponent.h"
#include "KWLightingOutage.generated.h"

class ULightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;

UCLASS()
class UKWLightingOutage : public UActorComponent
{
    GENERATED_BODY()

public:
    UKWLightingOutage();
    void Update(float DeltaSeconds);
    bool IsDark() const { return Phase == EPhase::Dark; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    enum class EPhase : uint8 { Lit, Surging, Dark };

    struct FLightState
    {
        TWeakObjectPtr<ULightComponent> Component;
        float NormalIntensity;
        float LastAppliedIntensity;
    };

    bool BeginSurge();
    void SetSurgeMultiplier(float Multiplier);
    void RestoreLighting();
    void ScheduleOutage();

    UPROPERTY()
    USoundBase* OutageSound = nullptr;

    UPROPERTY()
    USoundBase* RestoreSound = nullptr;

    UPROPERTY()
    UMaterialInterface* FixtureMaterial = nullptr;

    UPROPERTY(Transient)
    UMaterialInstanceDynamic* FixtureGlow = nullptr;

    TArray<FLightState> Lights;
    float NormalFixtureGlow = 0.f;
    float SecondsRemaining = 0.f;
    EPhase Phase = EPhase::Lit;
};
