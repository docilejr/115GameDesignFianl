#include "KWGhostSight.h"
#include "KWPlayerController.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "ConvexVolume.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Navigation/PathFollowingComponent.h"
#include "SceneView.h"

bool KWGhostView::IntersectsFrame(const FSceneViewProjectionData& View, const FBox& MeshBox)
{
    FConvexVolume Frustum;
    GetViewFrustumBounds(Frustum, View.ComputeViewProjectionMatrix(), true);
    return Frustum.IntersectBox(MeshBox.GetCenter(), MeshBox.GetExtent());
}

bool KWGhostView::FObservation::Update(bool bVisible, float DeltaSeconds)
{
    constexpr float ReleaseDelay = 0.15f;
    HiddenSeconds = bVisible ? 0.f : FMath::Min(ReleaseDelay, HiddenSeconds + DeltaSeconds);
    return HiddenSeconds < ReleaseDelay;
}

UKWGhostSight::UKWGhostSight()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UKWGhostSight::BeginPlay()
{
    Super::BeginPlay();
    // Only the lethal trigger counts. The ghost also has nonlethal movement collision.
    TInlineComponentArray<UPrimitiveComponent*> Parts;
    GetOwner()->GetComponents(Parts);
    for (UPrimitiveComponent* Part : Parts)
    {
        if (Part->GetFName() == FName(TEXT("KillCollision")))
        {
            Part->OnComponentBeginOverlap.AddUniqueDynamic(this, &UKWGhostSight::OnKillOverlap);
        }
    }
}

void UKWGhostSight::OnKillOverlap(UPrimitiveComponent* Trigger, AActor* OtherActor,
    UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    if (OtherActor && Observer.IsValid() && OtherActor == Observer->GetPawn())
    {
        ForwardCatch();
    }
}

void UKWGhostSight::ObserveFrom(APlayerController* Player)
{
    Observer = Player;
    AddTickPrerequisiteActor(Player);
    if (ACharacter* Ghost = Cast<ACharacter>(GetOwner()))
    {
        Ghost->GetCharacterMovement()->AddTickPrerequisiteComponent(this);
    }
}

bool UKWGhostSight::CanSeeMesh(const ACharacter& Ghost, APlayerController& Player) const
{
    ULocalPlayer* Local = Player.GetLocalPlayer();
    FSceneViewProjectionData View;
    if (!Local || !Local->ViewportClient || !Local->ViewportClient->Viewport ||
        !Local->GetProjectionData(Local->ViewportClient->Viewport, eSSP_FULL, View))
    {
        return true; // Wait for a valid view during level startup or resize.
    }

    const USkeletalMeshComponent* Mesh = Ghost.GetMesh();
    if (!Mesh || !Mesh->IsVisible() || Ghost.IsHidden())
    {
        return false;
    }
    const FBox Bounds = Mesh->Bounds.GetBox(); // Leave the larger kill trigger out of the silhouette.
    if (!KWGhostView::IntersectsFrame(View, Bounds))
    {
        return false;
    }

    const FVector From = View.ViewOrigin;
    const FVector Center = Bounds.GetCenter();
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(KWGhostSight), true, Player.GetPawn());
    Sight.AddIgnoredActor(&Ghost);
    const auto ClearTo = [&](const FVector& Point)
    {
        return !GetWorld()->LineTraceTestByChannel(From, Point, ECC_Visibility, Sight);
    };
    if (ClearTo(Center))
    {
        return true;
    }

    // A door frame may hide the torso with a shoulder or a foot still exposed.
    // An actual on-screen render also covers narrow openings between the probes.
    const float DrawTime = Mesh->GetLastRenderTimeOnScreen();
    if (DrawTime > 0.f && GetWorld()->TimeSeconds - DrawTime <= 0.08f)
    {
        return true;
    }
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                            (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
                            (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
        if (ClearTo(Point))
        {
            return true;
        }
    }
    return false;
}

void UKWGhostSight::SetBlinkBoost(bool bEnable)
{
    if (bEnable == bBlinkBoost)
    {
        return;
    }
    ACharacter* Ghost = Cast<ACharacter>(GetOwner());
    UCharacterMovementComponent* Movement = Ghost ? Ghost->GetCharacterMovement() : nullptr;
    if (!Movement)
    {
        return;
    }
    if (bEnable)
    {
        WalkSpeedBeforeBlink = Movement->MaxWalkSpeed;
        Movement->MaxWalkSpeed = WalkSpeedBeforeBlink * 2.f;
    }
    else
    {
        Movement->MaxWalkSpeed = WalkSpeedBeforeBlink;
    }
    bBlinkBoost = bEnable;
}

void UKWGhostSight::EndPlay(const EEndPlayReason::Type Reason)
{
    SetBlinkBoost(false);
    Super::EndPlay(Reason);
}

void UKWGhostSight::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    ACharacter* Ghost = Cast<ACharacter>(GetOwner());
    AAIController* AI = Ghost ? Cast<AAIController>(Ghost->GetController()) : nullptr;
    UBlackboardComponent* Board = AI ? AI->GetBlackboardComponent() : nullptr;
    const AKWPlayerController* Viewer = Cast<AKWPlayerController>(Observer.Get());
    const bool bBlind = Board && Viewer && Viewer->AreEyesClosed();
    SetBlinkBoost(bBlind);
    if (!Board || !Observer.IsValid())
    {
        return;
    }

    if (AI != LastController.Get())
    {
        LastController = AI;
        bRemovedOldTimer = false;
        Observation = KWGhostView::FObservation();
    }
    // BP_GhostAIController starts this looping timer after setting TargetActor and
    // starting BT_Ghost. Replace its sole IsObserved writer, leaving both of those intact.
    static const FString OldTimer(TEXT("CheckObservation"));
    if (!bRemovedOldTimer && UKismetSystemLibrary::K2_TimerExists(AI, OldTimer))
    {
        UKismetSystemLibrary::K2_ClearTimer(AI, OldTimer);
        bRemovedOldTimer = true;
    }

    static const FName IsObserved(TEXT("IsObserved"));
    // The normal off-screen grace period would cancel most of a short blink.
    const bool bWatched = !bBlind && Observation.Update(CanSeeMesh(*Ghost, *Observer.Get()), DeltaTime);
    if (bWatched != Board->GetValueAsBool(IsObserved))
    {
        Board->SetValueAsBool(IsObserved, bWatched);
    }
    // A MoveTo or its braking velocity can already be active on the frame the ghost
    // re-enters view. Stop it before CharacterMovement ticks, including residual drift.
    if (bWatched && (AI->GetMoveStatus() != EPathFollowingStatus::Idle || !Ghost->GetVelocity().IsNearlyZero()))
    {
        AI->StopMovement();
        Ghost->GetCharacterMovement()->StopMovementImmediately();
    }
}

void UKWGhostSight::ForwardCatch()
{
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(Observer.Get()))
    {
        Player->PlayerCaught(Cast<ACharacter>(GetOwner()));
    }
}
