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
}

UCLASS()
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

private:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    void StartMoan();
    void ScheduleNextMoan();

    UFUNCTION()
    void PlayGhostMoan();

    UFUNCTION()
    void OnMoanFinished();

    UFUNCTION()
    void OnKillOverlap(UPrimitiveComponent* Trigger, AActor* OtherActor, UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

    bool CanSeeMesh(const ACharacter& Ghost, APlayerController& Player) const;

    UPROPERTY()
    USoundBase* GhostMoanCue = nullptr;

    UPROPERTY()
    UAudioComponent* MoanAudio = nullptr;

    FTimerHandle MoanTimer;
    TWeakObjectPtr<APlayerController> Observer;
    TWeakObjectPtr<AAIController> LastController;
    KWGhostView::FObservation Observation;
    bool bRemovedOldTimer = false;
    bool bMoanShuttingDown = false;
};
