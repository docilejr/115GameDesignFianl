#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "KWGhostSight.generated.h"

class UPrimitiveComponent;
class AAIController;
class ACharacter;
class APlayerController;
struct FSceneViewProjectionData;

namespace KWGhostView
{
    bool IntersectsFrame(const FSceneViewProjectionData& View, const FBox& MeshBox);

    struct FObservation
    {
        bool Update(bool bVisible, float DeltaSeconds);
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
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void SetBlinkBoost(bool bEnable);

    UFUNCTION()
    void OnKillOverlap(UPrimitiveComponent* Trigger, AActor* OtherActor, UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

    bool CanSeeMesh(const ACharacter& Ghost, APlayerController& Player) const;

    TWeakObjectPtr<APlayerController> Observer;
    TWeakObjectPtr<AAIController> LastController;
    KWGhostView::FObservation Observation;
    float WalkSpeedBeforeBlink = 0.f;
    bool bBlinkBoost = false;
    bool bRemovedOldTimer = false;
};
