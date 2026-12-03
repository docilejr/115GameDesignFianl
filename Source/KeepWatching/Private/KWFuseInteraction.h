#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "KWFuseInteraction.generated.h"

class APlayerController;

UCLASS()
class UKWFuseInteraction : public UActorComponent
{
    GENERATED_BODY()

public:
    void Update(APlayerController& Player, float DeltaSeconds);
    void Press(APlayerController& Player);
    void Release(bool bCancelPawnHold = false);
    void LeaveGameplay();
    bool HasPrompt() const { return Focus.IsValid(); }
    bool HasFeedback() const { return FeedbackSeconds > 0.f; }
    float GetProgress() const;
    int32 GetRepairedCount() const { return RepairedCount; }
    bool HasRestoredPower() const { return RepairedCount >= RequiredBoxes; }
    static constexpr int32 RequiredBoxes = 3;

private:
    AActor* FindTarget(APlayerController& Player) const;

    TWeakObjectPtr<AActor> Focus;
    TWeakObjectPtr<AActor> Held;
    TMap<TWeakObjectPtr<AActor>, float> ProgressByBox;
    int32 RepairedCount = 0;
    float FeedbackSeconds = 0.f;
    bool bPawnOwnsHold = false;
};
