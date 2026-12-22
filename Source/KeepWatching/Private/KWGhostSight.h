#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "KWGhostSight.generated.h"

class UPrimitiveComponent;
class USkeletalMeshComponent;
class USpotLightComponent;
class UAudioComponent;
class USoundBase;
class AAIController;
class ACharacter;
class APlayerController;
struct FSceneViewProjectionData;

namespace KWGhostView
{
    bool IntersectsFrame(const FSceneViewProjectionData& View, const FBox& MeshBox);
    bool IsIlluminated(const USkeletalMeshComponent& Mesh, const USpotLightComponent& Light);

    struct FObservation
    {
        bool Update(bool bObserved, float DeltaSeconds, bool bBlackout = false);
        float HiddenSeconds = 0.f;
    };

    struct FStare
    {
        bool Update(bool bStaring, float DeltaSeconds, float Limit);
        double Elapsed = 0.0;
    };
}

UCLASS(Blueprintable)
class UKWGhostSight : public UActorComponent
{
    GENERATED_BODY()

public:
    UKWGhostSight();
    UFUNCTION()
    void ForwardCatch();

    void ObserveFrom(APlayerController* Player);
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

protected:
    /** Continuous open-eyed visibility required before the event fires. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stare", meta = (ClampMin = "0.0", Units = "s"))
    float StareSeconds = 5.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stare", meta = (ClampMin = "0.01", Units = "s"))
    float FlickerSeconds = 0.1f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stare", meta = (ClampMin = "0.0", Units = "m"))
    float MinApproachMeters = 2.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stare", meta = (ClampMin = "0.0", Units = "m"))
    float MaxApproachMeters = 4.f;

    /** At or inside this distance the flicker still plays, but the ghost stays put. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stare", meta = (ClampMin = "0.0", Units = "m"))
    float StopDistanceMeters = 2.f;

    UFUNCTION(BlueprintImplementableEvent, Category = "Stare")
    void StareLimitReached();

    UFUNCTION(BlueprintCallable, Category = "Stare")
    void FlickerFixturesAndFlashlight(float Duration);

    /** Runs while the lights are still masked, on the frame they return. */
    UFUNCTION(BlueprintImplementableEvent, Category = "Stare")
    void StareFlickerEnding(float CurrentDistanceMeters);

    UFUNCTION(BlueprintCallable, Category = "Stare")
    bool TeleportToReachablePoint(float MinMeters, float MaxMeters);

private:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    void StartMoan();
    void ScheduleNextMoan();
    void FinishStareFlicker();

    UFUNCTION()
    void PlayGhostMoan();

    UFUNCTION()
    void OnMoanFinished();

    UFUNCTION()
    void OnKillOverlap(UPrimitiveComponent* Trigger, AActor* OtherActor, UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

    TOptional<bool> CanSeeMesh(const ACharacter& Ghost, APlayerController& Player) const;

    UPROPERTY()
    USoundBase* GhostMoanCue = nullptr;

    UPROPERTY()
    UAudioComponent* MoanAudio = nullptr;

    FTimerHandle MoanTimer;
    TWeakObjectPtr<UPrimitiveComponent> KillTrigger;
    TWeakObjectPtr<APlayerController> Observer;
    TWeakObjectPtr<AAIController> LastController;
    KWGhostView::FObservation Observation;
    KWGhostView::FStare Stare;
    bool bRemovedOldTimer = false;
    bool bMoanShuttingDown = false;
};
