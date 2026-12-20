#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "KWFuseInteraction.generated.h"

class ACameraActor;
class APawn;
class APlayerController;
class UAudioComponent;
class UMeshComponent;
class USoundBase;
class USoundCue;
class USpotLightComponent;
class UStaticMeshComponent;

namespace KWFuseView
{
    // Front is the horizontal direction the box's door faces (zero when unknown, which allows any side).
    // ToPawn is the horizontal unit direction from the box to the player.
    bool IsInFront(const FVector& Front, bool bTwoSided, const FVector& ToPawn);

    // Distance from the door at which a face of the given half size fills Fill of the screen.
    // FOV is horizontal, in degrees, as UE cameras use it.
    float CloseUpDistance(float HalfWidth, float HalfHeight, float FOV, float Aspect, float Fill);
}

// How a fuse box mesh sits in the level: measured once per box from its mesh bounds.
struct FKWFuseFacing
{
    FVector Center = FVector::ZeroVector;
    FVector Front = FVector::ZeroVector;
    float HalfWidth = 0.f;
    float HalfHeight = 0.f;
    float HalfDepth = 0.f;
    bool bTwoSided = false;
};

UCLASS()
class UKWFuseInteraction : public UActorComponent
{
    GENERATED_BODY()

public:
    UKWFuseInteraction();
    void InitializeFlashlight(APawn& Pawn);
    AActor* GetGroundFlashlight() const { return GroundFlashlight.Get(); }
    void Update(APlayerController& Player, float DeltaSeconds);
    void Press(APlayerController& Player);
    void Release(bool bCancelPawnHold = false);
    void LeaveGameplay();
    bool HasPrompt() const { return Focus.IsValid(); }
    bool HasFlashlightPrompt() const { return !bFlashlightPickedUp && Focus.IsValid() && Focus == GroundFlashlight; }
    bool HasFeedback() const { return FeedbackSeconds > 0.f; }
    float GetProgress() const;
    int32 GetRepairedCount() const { return RepairedCount; }
    bool HasRestoredPower() const { return RepairedCount >= RequiredBoxes; }
    static constexpr int32 RequiredBoxes = 3;

private:
    AActor* FindTarget(APlayerController& Player) const;
    const FKWFuseFacing& GetFacing(AActor& Box) const;
    void BeginCloseUp(APlayerController& Player, AActor& Box);
    void EndCloseUp();
    void StartRepairAudio();
    void PlayRepairAudio(AActor& Box);
    void StopRepairAudio();
    void ShowPawnMeshes();

    UPROPERTY()
    USoundCue* GeneratorRunningCue;

    UPROPERTY()
    USoundBase* RepairLoopSound = nullptr;

    TWeakObjectPtr<UAudioComponent> RepairAudio;
    float RepairAudioDelay = -1.f;

    TWeakObjectPtr<AActor> Focus;
    TWeakObjectPtr<AActor> Held;
    TWeakObjectPtr<AActor> GroundFlashlight;
    TWeakObjectPtr<UStaticMeshComponent> FlashlightMesh;
    TWeakObjectPtr<USpotLightComponent> FlashlightLight;
    bool bFlashlightPickedUp = false;
    TMap<TWeakObjectPtr<AActor>, float> ProgressByBox;
    mutable TMap<TWeakObjectPtr<AActor>, FKWFuseFacing> FacingByBox;
    int32 RepairedCount = 0;
    float FeedbackSeconds = 0.f;
    bool bPawnOwnsHold = false;

    // Close-up camera that locks the view on the box being repaired.
    TWeakObjectPtr<ACameraActor> CloseUpCamera;
    TWeakObjectPtr<APlayerController> CloseUpPlayer;
    TWeakObjectPtr<APawn> LockedPawn;
    TArray<TWeakObjectPtr<UMeshComponent>> HiddenMeshes;
    float ShowPawnIn = 0.f;
};
