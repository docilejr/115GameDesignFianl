#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "KWFuseInteraction.generated.h"

class APlayerController;
class UMaterialInterface;
class UStaticMesh;

namespace KWFuseZone
{
    // The small square on the floor in front of a fuse box. The player must stand on it to repair.
    struct FStandZone
    {
        FVector Center = FVector::ZeroVector;  // Middle of the square, at the box's center height.
        FVector Forward = FVector::ForwardVector; // Horizontal, pointing away from the box's front face.
        FVector Right = FVector::RightVector;
        FVector FocusPoint = FVector::ZeroVector; // Where the camera turns to while repairing.
        float HalfDepth = 35.f;
        float HalfWidth = 40.f;

        bool Contains(const FVector& Location) const;
    };

    // Builds the square in front of a face. BoxCenter/BoxHalfDepth describe the box along Front.
    FStandZone MakeZone(const FVector& BoxCenter, const FVector& Front, float BoxHalfDepth);
}

UCLASS()
class UKWFuseInteraction : public UActorComponent
{
    GENERATED_BODY()

public:
    UKWFuseInteraction();

    void Update(APlayerController& Player, float DeltaSeconds);
    void Press(APlayerController& Player);
    void Release(bool bCancelPawnHold = false);
    void LeaveGameplay();
    bool HasPrompt() const { return Focus.IsValid(); }
    // Aiming at an unrepaired box from outside its stand square.
    bool NeedsStandZone() const { return bNeedsStandZone; }
    bool HasFeedback() const { return FeedbackSeconds > 0.f; }
    float GetProgress() const;
    int32 GetRepairedCount() const { return RepairedCount; }
    bool HasRestoredPower() const { return RepairedCount >= RequiredBoxes; }
    static constexpr int32 RequiredBoxes = 3;

private:
    AActor* FindTarget(APlayerController& Player);
    const KWFuseZone::FStandZone* GetZone(AActor& Box);
    void PlaceMarkers();
    void RemoveMarker(AActor& Box);
    void UpdateCameraFocus(APlayerController& Player, float DeltaSeconds);
    void ResetCameraFocus();

    UPROPERTY()
    UStaticMesh* MarkerMesh;

    UPROPERTY()
    UMaterialInterface* MarkerMaterial;

    TWeakObjectPtr<AActor> Focus;
    TWeakObjectPtr<AActor> Held;
    TMap<TWeakObjectPtr<AActor>, float> ProgressByBox;
    TMap<TWeakObjectPtr<AActor>, KWFuseZone::FStandZone> Zones;
    TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<AActor>> Markers;
    TWeakObjectPtr<APlayerController> LastPlayer;
    int32 RepairedCount = 0;
    float FeedbackSeconds = 0.f;
    float FocusAlpha = 0.f;
    float BaseFov = 90.f;
    bool bFovLocked = false;
    bool bMarkersPlaced = false;
    bool bNeedsStandZone = false;
    bool bPawnOwnsHold = false;
};
