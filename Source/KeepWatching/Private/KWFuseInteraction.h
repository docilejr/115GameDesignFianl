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

namespace KWFlashlightBattery
{
    // Drains remaining battery seconds only while the flashlight is turned on.
    float Drain(float RemainingSeconds, float DeltaSeconds, bool bLightOn);

    // Normalized [0, 1] remaining battery fraction.
    float Percent(float RemainingSeconds, float DurationSeconds);

    // Maps [0, 1] battery percent onto the non-transparent UV span [MinU, MaxU] of KW-Flash-03
    // so 0% is completely empty and >0% maps cleanly across the visible battery bars.
    float MappedFillPercent(float BatteryPercent, float MinU, float MaxU, bool bRightToLeft);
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
    void SetFlashlightSuppressed(bool bSuppressed);
    AActor* GetGroundFlashlight() const { return GroundFlashlight.Get(); }
    void Update(APlayerController& Player, float DeltaSeconds);
    void Press(APlayerController& Player);
    void Release(bool bCancelPawnHold = false);
    void LeaveGameplay();
    bool HasPrompt() const { return Focus.IsValid(); }
    bool HasFlashlightPrompt() const { return !bFlashlightPickedUp && Focus.IsValid() && Focus == GroundFlashlight; }
    bool IsFlashlightPickedUp() const { return bFlashlightPickedUp; }
    // The ground beam can stop a ghost before pickup, but never powers the player's HUD.
    const USpotLightComponent* GetActiveFlashlight() const;
    bool IsFlashlightOn() const { return bFlashlightPickedUp && GetActiveFlashlight() != nullptr; }
    bool IsFlashlightDepleted() const { return FlashlightBatteryRemaining <= 0.f; }
    float GetFlashlightBatteryRemaining() const { return FlashlightBatteryRemaining; }
    float GetFlashlightBatteryDuration() const { return FlashlightBatteryDuration; }
    float GetFlashlightBatteryPercent() const;
    bool HasFeedback() const { return FeedbackSeconds > 0.f; }
    float GetProgress() const;
    int32 GetRepairedCount() const { return RepairedCount; }
    bool HasRestoredPower() const { return RepairedCount >= RequiredBoxes; }
    static constexpr int32 RequiredBoxes = 3;

    // Total battery life in seconds once the flashlight is picked up (editable in UE Editor).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight", meta = (ClampMin = "1.0"))
    float FlashlightBatteryDuration = 60.f;

private:
    void UpdateFlashlightBattery(float DeltaSeconds);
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
    TWeakObjectPtr<USpotLightComponent> GroundBeam;
    TWeakObjectPtr<UStaticMeshComponent> FlashlightMesh;
    TWeakObjectPtr<USpotLightComponent> FlashlightLight;
    bool bFlashlightPickedUp = false;
    bool bFlashlightSuppressed = false;
    bool bGroundBeamWasHidden = false;
    float FlashlightBatteryRemaining = 200.f;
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
