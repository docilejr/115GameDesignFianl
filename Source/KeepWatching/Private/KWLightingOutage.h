#pragma once

#include "Components/ActorComponent.h"
#include "KWLightingOutage.generated.h"

class ULightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;

/** Native clock and light access for BP_LightingManager on the local player controller. */
UCLASS(Abstract, Blueprintable, BlueprintType)
class UKWLightingOutage : public UActorComponent
{
    GENERATED_BODY()

public:
    UKWLightingOutage();
    void Update(float DeltaSeconds);
    void BeginFlicker(float Duration, FSimpleDelegate BeforeRestore);

    /** Begin the regular surge on the next gameplay frame if power is stable. */
    UFUNCTION(BlueprintCallable, Category = "Lighting")
    void TriggerOutage();

    /** Briefly interrupt fixtures and the flashlight without changing the regular cycle. */
    UFUNCTION(BlueprintCallable, Category = "Lighting")
    void TriggerFlicker(float Duration = 0.1f);

    UFUNCTION(BlueprintPure, Category = "Lighting")
    bool IsFlickering() const { return FlickerRemaining > 0.f; }

    UFUNCTION(BlueprintPure, Category = "Lighting")
    bool IsDark() const { return Phase == EPhase::Dark || IsFlickering(); }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    /** Time from restoration to the next cutoff, including the surge. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lighting|Cycle", meta = (ClampMin = "0.01", Units = "s"))
    float MinLitSeconds = 20.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lighting|Cycle", meta = (ClampMin = "0.01", Units = "s"))
    float MaxLitSeconds = 40.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lighting|Cycle", meta = (ClampMin = "0.01", Units = "s"))
    float SurgeSeconds = 0.5f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lighting|Cycle", meta = (ClampMin = "0.01", Units = "s"))
    float DarkSeconds = 15.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lighting|Cycle", meta = (ClampMin = "1.0"))
    float PeakMultiplier = 3.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lighting|Sounds")
    USoundBase* OutageSound = nullptr;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lighting|Sounds")
    USoundBase* RestoreSound = nullptr;

    UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "Lighting|Cycle", meta = (BlueprintProtected))
    void PlanNextOutage();

    UFUNCTION(BlueprintCallable, Category = "Lighting|Cycle", meta = (BlueprintProtected))
    void ScheduleOutage(float LitSeconds);

    UFUNCTION(BlueprintImplementableEvent, Category = "Lighting|Cycle")
    void SurgeProgress(float Alpha);

    UFUNCTION(BlueprintCallable, Category = "Lighting|Cycle", meta = (BlueprintProtected))
    void SetSurgeMultiplier(float Multiplier);

    UFUNCTION(BlueprintImplementableEvent, Category = "Lighting|Cycle")
    void BlackoutDue();

    UFUNCTION(BlueprintCallable, Category = "Lighting|Cycle", meta = (BlueprintProtected))
    void CutPower(float Duration);

    UFUNCTION(BlueprintImplementableEvent, Category = "Lighting|Cycle")
    void RestorationDue();

    UFUNCTION(BlueprintCallable, Category = "Lighting|Cycle", meta = (BlueprintProtected))
    void RestoreLighting();

    UFUNCTION(BlueprintImplementableEvent, Category = "Lighting|Flicker")
    void FlickerStarted();

    UFUNCTION(BlueprintImplementableEvent, Category = "Lighting|Flicker")
    void FlickerEnded();

    UFUNCTION(BlueprintCallable, Category = "Lighting|Flicker", meta = (BlueprintProtected))
    void SetLightsVisible(bool bVisible);

    UFUNCTION(BlueprintCallable, Category = "Lighting|Flicker", meta = (BlueprintProtected))
    void ResumeFixtures();

    UFUNCTION(BlueprintCallable, Category = "Lighting|Flicker", meta = (BlueprintProtected))
    void SetFlashlightSuppressed(bool bSuppressed);

private:
    enum class EPhase : uint8 { Lit, Surging, Dark };

    struct FLightState
    {
        TWeakObjectPtr<ULightComponent> Component;
        float NormalIntensity;
        float LastAppliedIntensity;
    };

    bool CollectLights();

    UPROPERTY()
    UMaterialInterface* FixtureMaterial = nullptr;

    UPROPERTY(Transient)
    UMaterialInstanceDynamic* FixtureGlow = nullptr;

    TArray<FLightState> Lights;
    float NormalFixtureGlow = 0.f;
    float SecondsRemaining = 0.f;
    float FlickerRemaining = 0.f;
    FSimpleDelegate OnFlickerEnding;
    EPhase Phase = EPhase::Lit;
};
