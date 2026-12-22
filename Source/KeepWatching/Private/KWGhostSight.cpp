#include "KWGhostSight.h"
#include "KWFuseInteraction.h"
#include "KWPlayerController.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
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
#include "PhysicsEngine/PhysicsAsset.h"
#include "SceneView.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

bool KWGhostView::IntersectsFrame(const FSceneViewProjectionData& View, const FBox& MeshBox)
{
    FConvexVolume Frustum;
    GetViewFrustumBounds(Frustum, View.ComputeViewProjectionMatrix(), true);
    return Frustum.IntersectBox(MeshBox.GetCenter(), MeshBox.GetExtent());
}

bool KWGhostView::IsIlluminated(const USkeletalMeshComponent& Mesh, const USpotLightComponent& Light)
{
    if (!Mesh.IsVisible() || Mesh.GetOwner()->IsHidden() || Light.Intensity <= 0.f ||
        !Light.bAffectsWorld || !Light.AffectsBounds(Mesh.Bounds))
    {
        return false;
    }

    const FVector Origin = Light.GetComponentLocation();
    const FVector Direction = Light.GetDirection();
    const float CosAngle = Light.GetCosHalfConeAngle();
    const float RangeSquared = FMath::Square(Light.AttenuationRadius);
    FCollisionQueryParams Trace(SCENE_QUERY_STAT(KWGhostFlashlight), true, Light.GetOwner());
    // The ground spotlight and its solid flashlight casing are separate actors.
    if (AActor* Casing = Light.GetOwner()->GetAttachParentActor())
    {
        Trace.AddIgnoredActor(Casing);
    }
    Trace.AddIgnoredActor(Mesh.GetOwner());
    const auto Reaches = [&](const FVector& Point)
    {
        const FVector Offset = Point - Origin;
        const float DistanceSquared = Offset.SizeSquared();
        return DistanceSquared < RangeSquared &&
            FVector::DotProduct(Direction, Offset) > CosAngle * FMath::Sqrt(DistanceSquared) &&
            !Mesh.GetWorld()->LineTraceTestByChannel(Origin, Point, ECC_Visibility, Trace);
    };

    // A single exposed joint counts, including hands and toes without their own physics bodies.
    for (int32 Bone = 0; Bone < Mesh.GetNumBones(); ++Bone)
    {
        if (Reaches(Mesh.GetBoneTransform(Bone).GetLocation()))
        {
            return true;
        }
    }

    // Catch the beam grazing a limb between joints. Only use the posed body's capsules,
    // never the character's larger movement capsule or kill trigger.
    if (const UPhysicsAsset* Physics = Mesh.GetPhysicsAsset())
    {
        const FVector End = Origin + Direction * Light.AttenuationRadius;
        for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
        {
            const int32 Bone = Mesh.GetBoneIndex(Body->BoneName);
            if (Bone == INDEX_NONE)
            {
                continue;
            }
            const FTransform Pose = Mesh.GetBoneTransform(Bone);
            for (const FKSphylElem& Capsule : Body->AggGeom.SphylElems)
            {
                const FTransform Shape = Capsule.GetTransform() * Pose;
                const FVector Center = Shape.GetLocation();
                const FVector HalfAxis = Shape.TransformVector(FVector(0.f, 0.f, Capsule.Length * 0.5f));
                FVector OnBody, OnBeam;
                FMath::SegmentDistToSegmentSafe(Center - HalfAxis, Center + HalfAxis, Origin, End, OnBody, OnBeam);
                const float Radius = Capsule.GetScaledRadius(Pose.GetScale3D());
                if (Reaches(OnBody + (OnBeam - OnBody).GetClampedToMaxSize(Radius)))
                {
                    return true;
                }
            }
        }
    }
    return false;
}

bool KWGhostView::FObservation::Update(bool bObserved, float DeltaSeconds, bool bBlackout)
{
    constexpr float ReleaseDelay = 0.15f;
    // In darkness, release immediately when the beam moves away or the battery runs out.
    const float Elapsed = bBlackout ? ReleaseDelay : HiddenSeconds + DeltaSeconds;
    HiddenSeconds = bObserved ? 0.f : FMath::Min(ReleaseDelay, Elapsed);
    return HiddenSeconds < ReleaseDelay;
}

UKWGhostSight::UKWGhostSight()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
    static ConstructorHelpers::FObjectFinder<USoundBase> MoanCue(
        TEXT("/Game/GhostAI/Ghost_Moan.Ghost_Moan"));
    GhostMoanCue = MoanCue.Object;
}

void UKWGhostSight::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bMoanShuttingDown = true;
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(MoanTimer);
    }
    if (MoanAudio)
    {
        MoanAudio->OnAudioFinished.RemoveDynamic(this, &UKWGhostSight::OnMoanFinished);
        MoanAudio->Stop();
    }
    Super::EndPlay(EndPlayReason);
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
    StartMoan();
}

void UKWGhostSight::StartMoan()
{
    AActor* Owner = GetOwner();
    if (bMoanShuttingDown || MoanAudio || !GhostMoanCue || !Owner || !Owner->GetRootComponent() || !GetWorld())
    {
        return;
    }
    MoanAudio = NewObject<UAudioComponent>(Owner, TEXT("GhostMoanAudio"));
    MoanAudio->bAutoActivate = false;
    MoanAudio->bAutoDestroy = false;
    MoanAudio->bAllowSpatialization = true;
    MoanAudio->SetSound(GhostMoanCue);
    MoanAudio->SetupAttachment(Owner->GetRootComponent());
    MoanAudio->RegisterComponent();
    MoanAudio->OnAudioFinished.AddUniqueDynamic(this, &UKWGhostSight::OnMoanFinished);
    ScheduleNextMoan();
}

void UKWGhostSight::ScheduleNextMoan()
{
    if (bMoanShuttingDown || !MoanAudio)
    {
        return;
    }
    if (UWorld* World = GetWorld())
    {
        const float Delay = FMath::FRandRange(3.f, 5.f);
        World->GetTimerManager().SetTimer(MoanTimer, this, &UKWGhostSight::PlayGhostMoan, Delay, false);
    }
}

void UKWGhostSight::PlayGhostMoan()
{
    if (bMoanShuttingDown || !MoanAudio || !GhostMoanCue)
    {
        return;
    }
    MoanAudio->Play(0.f);
}

void UKWGhostSight::OnMoanFinished()
{
    ScheduleNextMoan();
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

    // Seen only when part of the body is on screen with nothing blocking the line to the eye.
    // Render time is not used: occlusion culling is conservative and the camera-feed scene
    // capture also marks the mesh as drawn, so it reports the ghost as seen through walls.
    FConvexVolume Frustum;
    GetViewFrustumBounds(Frustum, View.ComputeViewProjectionMatrix(), true);
    const FVector From = View.ViewOrigin;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(KWGhostSight), true, Player.GetPawn());
    Sight.AddIgnoredActor(&Ghost);
    const auto Sees = [&](const FVector& Point)
    {
        return Frustum.IntersectSphere(Point, 0.f) &&
            !GetWorld()->LineTraceTestByChannel(From, Point, ECC_Visibility, Sight);
    };
    // A door frame may hide the torso with a shoulder or a foot still exposed. Probe the
    // skeleton's bones, which lie on the body, unlike the corners of its bounding box.
    // One point alone does not count: a hand clipping through a seam between two wall
    // pieces would otherwise freeze the ghost while the player sees only the wall.
    constexpr int32 RequiredPoints = 2;
    int32 Exposed = Sees(Bounds.GetCenter()) ? 1 : 0;
    for (int32 Bone = 0; Bone < Mesh->GetNumBones() && Exposed < RequiredPoints; ++Bone)
    {
        Exposed += Sees(Mesh->GetBoneTransform(Bone).GetLocation()) ? 1 : 0;
    }
    return Exposed >= RequiredPoints;
}

void UKWGhostSight::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    ACharacter* Ghost = Cast<ACharacter>(GetOwner());
    AAIController* AI = Ghost ? Cast<AAIController>(Ghost->GetController()) : nullptr;
    UBlackboardComponent* Board = AI ? AI->GetBlackboardComponent() : nullptr;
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
    const AKWPlayerController* Player = Cast<AKWPlayerController>(Observer.Get());
    const bool bBlackout = Player && Player->IsLightingBlackout();
    bool bObserved;
    if (bBlackout)
    {
        const USpotLightComponent* Light = Player->GetInteraction().GetActiveFlashlight();
        bObserved = Light && Ghost->GetMesh() && KWGhostView::IsIlluminated(*Ghost->GetMesh(), *Light);
    }
    else
    {
        bObserved = CanSeeMesh(*Ghost, *Observer.Get());
    }
    const bool bWatched = Observation.Update(bObserved, DeltaTime, bBlackout);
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
