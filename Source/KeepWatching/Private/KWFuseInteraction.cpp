#include "KWFuseInteraction.h"
#include "KWGameInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
    constexpr float Reach = 250.f;
    constexpr float RepairSeconds = 5.f;
    const FName ObjectiveTag(TEXT("KW_Objectives"));

    bool IsGreyboxFuse(const AActor& Actor)
    {
        return Actor.GetClass() == AStaticMeshActor::StaticClass() && Actor.ActorHasTag(ObjectiveTag);
    }

    // The optional BPI_Interactable from the repair branch has a single bool output.
    // Resolve it on the hit actor so the original school map has no dependency on that asset.
    bool CanUseRepairInterface(AActor& Actor)
    {
        UFunction* CanUse = Actor.FindFunction(TEXT("CanInteract"));
        UBoolProperty* Result = CanUse ? FindField<UBoolProperty>(CanUse, TEXT("bCanInteract")) : nullptr;
        if (!Result || !Actor.FindFunction(TEXT("StartInteract")) || !Actor.FindFunction(TEXT("StopInteract")))
        {
            return false;
        }
        FStructOnScope Params(CanUse);
        Actor.ProcessEvent(CanUse, Params.GetStructMemory());
        return Result->GetPropertyValue_InContainer(Params.GetStructMemory());
    }
}

AActor* UKWFuseInteraction::FindTarget(APlayerController& Player) const
{
    APawn* Pawn = Player.GetPawn();
    if (!Pawn)
    {
        return nullptr;
    }
    FVector Eye;
    FRotator Rotation;
    Player.GetPlayerViewPoint(Eye, Rotation);
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(KWFuseInteraction), false, Pawn);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Rotation.Vector() * Reach, ECC_Visibility, Query))
    {
        return nullptr;
    }

    AActor* Target = Hit.GetActor();
    if (!Target)
    {
        return nullptr;
    }
    if (IsGreyboxFuse(*Target))
    {
        return ProgressByBox.FindRef(Target) < 1.f ? Target : nullptr;
    }
    return CanUseRepairInterface(*Target) ? Target : nullptr;
}

void UKWFuseInteraction::Update(APlayerController& Player, float DeltaSeconds)
{
    FeedbackSeconds = FMath::Max(0.f, FeedbackSeconds - DeltaSeconds);
    AActor* Target = FindTarget(Player);
    if (Focus.Get() != Target)
    {
        Release(true);
        Focus = Target;
    }
    if (Held.IsValid() && IsGreyboxFuse(*Held.Get()))
    {
        float& Progress = ProgressByBox.FindOrAdd(Held);
        Progress = FMath::Min(1.f, Progress + DeltaSeconds / RepairSeconds);
        if (Progress >= 1.f)
        {
            Held.Reset();
            Focus.Reset();
            ++RepairedCount;
            FeedbackSeconds = HasRestoredPower() ? 4.f : 1.25f;
            if (RepairedCount == RequiredBoxes)
            {
                if (UKWGameInstance* Game = Player.GetGameInstance<UKWGameInstance>())
                {
                    Game->OnPowerRestored.Broadcast();
                }
            }
        }
    }
}

void UKWFuseInteraction::Press(APlayerController& Player)
{
    // Re-trace on the input frame too so a stale prompt cannot interact through a wall.
    Update(Player, 0.f);
    AActor* Target = Focus.Get();
    if (!Target || Held.IsValid())
    {
        return;
    }
    Held = Target;
    if (!IsGreyboxFuse(*Target))
    {
        // FirstPersonCharacter on the repair branch already dispatches raw E to this target.
        // Leave its press (and its progress HUD) in charge when that graph is present.
        bPawnOwnsHold = Player.GetPawn()->FindFunction(TEXT("TraceInteract")) != nullptr;
        if (!bPawnOwnsHold)
        {
            Target->ProcessEvent(Target->FindFunctionChecked(TEXT("StartInteract")), nullptr);
        }
    }
}

void UKWFuseInteraction::Release(bool bCancelPawnHold)
{
    if (AActor* Target = Held.Get())
    {
        if (!IsGreyboxFuse(*Target) && (!bPawnOwnsHold || bCancelPawnHold))
        {
            // Also cancels a Blueprint-owned hold when the menu opens or aim is lost.
            Target->ProcessEvent(Target->FindFunctionChecked(TEXT("StopInteract")), nullptr);
        }
    }
    Held.Reset();
    bPawnOwnsHold = false;
}

void UKWFuseInteraction::LeaveGameplay()
{
    Release(true);
    Focus.Reset();
    FeedbackSeconds = 0.f;
}

float UKWFuseInteraction::GetProgress() const
{
    return ProgressByBox.FindRef(Focus);
}
