#include "KWGhostSight.h"
#include "KWFuseInteraction.h"
#include "KWLightingOutage.h"
#include "KWPlayerController.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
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
#include "NavigationSystem.h"
#include "NavigationData.h"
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
            KillTrigger = Part;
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

bool KWGhostView::FStare::Update(bool bStaring, float DeltaSeconds, float Limit)
{
    Elapsed = bStaring ? Elapsed + DeltaSeconds : 0.f;
    // A sum of 300 float time steps at 60 Hz is slightly greater than 5.
    if (Elapsed > Limit + 1.e-6)
    {
        Elapsed = 0.f;
        return true;
    }
    return false;
}

TOptional<bool> UKWGhostSight::CanSeeMesh(const ACharacter& Ghost, APlayerController& Player) const
{
    ULocalPlayer* Local = Player.GetLocalPlayer();
    FSceneViewProjectionData View;
    if (!Local || !Local->ViewportClient || !Local->ViewportClient->Viewport ||
        !Local->GetProjectionData(Local->ViewportClient->Viewport, eSSP_FULL, View))
    {
        return {}; // Hold the ghost on startup or resize without counting a stare.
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
        Stare = {};
        return;
    }

    if (AI != LastController.Get())
    {
        LastController = AI;
        bRemovedOldTimer = false;
        Observation = KWGhostView::FObservation();
        Stare = {};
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
    const UKWLightingOutage* Lighting = Player ? Player->GetLightingManager() : nullptr;
    const bool bBlackout = Lighting && Lighting->IsDark();
    const bool bFlickering = Lighting && Lighting->IsFlickering();
    TOptional<bool> Visible;
    bool bObserved = true; // Hold the ghost until the relocation frame.
    if (bBlackout && !bFlickering)
    {
        const USpotLightComponent* Light = Player->GetInteraction().GetActiveFlashlight();
        bObserved = Light && Ghost->GetMesh() && KWGhostView::IsIlluminated(*Ghost->GetMesh(), *Light);
    }
    if (bObserved && !bFlickering)
    {
        Visible = CanSeeMesh(*Ghost, *Observer.Get());
        // A ground beam can freeze a ghost behind the player. It cannot count as staring.
        bObserved = bBlackout || Visible.Get(true);
    }
    const bool bStaring = Visible.Get(false) && Player && Player->CanStare();
    if (Stare.Update(bStaring, DeltaTime, StareSeconds))
    {
        StareLimitReached();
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

void UKWGhostSight::FlickerFixturesAndFlashlight(float Duration)
{
    const AKWPlayerController* Player = Cast<AKWPlayerController>(Observer.Get());
    if (UKWLightingOutage* Lighting = Player ? Player->GetLightingManager() : nullptr)
    {
        Lighting->BeginFlicker(Duration,
            FSimpleDelegate::CreateUObject(this, &UKWGhostSight::FinishStareFlicker));
    }
}

void UKWGhostSight::FinishStareFlicker()
{
    // Measure at the instant of relocation, after any movement during the flicker.
    APawn* Player = Observer.IsValid() ? Observer->GetPawn() : nullptr;
    if (Player && GetOwner())
    {
        StareFlickerEnding(GetOwner()->GetDistanceTo(Player) / 100.f);
    }
}

bool UKWGhostSight::TeleportToReachablePoint(float MinMeters, float MaxMeters)
{
    ACharacter* Ghost = Cast<ACharacter>(GetOwner());
    APawn* Player = Observer.IsValid() ? Observer->GetPawn() : nullptr;
    UWorld* World = GetWorld();
    UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
    if (!Ghost || !Player || !Nav || MaxMeters <= 0.f || MaxMeters < MinMeters)
    {
        return false;
    }

    const FVector Feet = Player->GetNavAgentLocation();
    const FNavAgentProperties& Agent = Ghost->GetNavAgentPropertiesRef();
    const ANavigationData* Data = Nav->GetNavDataForProps(Agent, Feet);
    FNavLocation Goal;
    if (!Data || !Nav->ProjectPointToNavigation(Feet, Goal, FVector(75.f, 75.f, 100.f), Data))
    {
        return false;
    }

    UCapsuleComponent* Capsule = Ghost->GetCapsuleComponent();
    const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(KWStareTeleport), false, Ghost);
    FCollisionResponseParams Response;
    Capsule->InitSweepCollisionParams(Query, Response);
    UPrimitiveComponent* PlayerBody = Cast<UPrimitiveComponent>(Player->GetRootComponent());
    const float MinCm = FMath::Max(0.f, MinMeters) * 100.f;
    const float MaxCm = MaxMeters * 100.f;
    const float StartAngle = FMath::FRandRange(0.f, 2.f * PI);
    // Spread the attempts around the player even in a narrow corridor.
    for (int32 Attempt = 0; Attempt < 128; ++Attempt)
    {
        const float Angle = StartAngle + Attempt * 2.39996323f; // Golden angle
        const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
        const FVector Sample = Goal.Location + Direction * FMath::FRandRange(MinCm, MaxCm);
        FNavLocation Point;
        if (!Nav->ProjectPointToNavigation(Sample, Point, FVector(125.f, 125.f, 80.f), Data))
        {
            continue;
        }
        // Recast heights are approximate. Place the actual capsule just above walkable ground.
        FHitResult Floor;
        const FVector Probe(0.f, 0.f, 50.f);
        if (!World->LineTraceSingleByChannel(Floor, Point.Location + Probe, Point.Location - Probe,
            Channel, Query, Response) || !Ghost->GetCharacterMovement()->IsWalkable(Floor))
        {
            continue;
        }
        const FVector Destination = Floor.ImpactPoint + FVector(0.f, 0.f, HalfHeight + 2.f);
        const float Distance = FVector::Dist(Player->GetActorLocation(), Destination);
        if (Distance < MinCm || Distance > MaxCm ||
            World->OverlapBlockingTestByChannel(Destination, FQuat::Identity, Channel,
                Capsule->GetCollisionShape(), Query, Response))
        {
            continue;
        }

        // The lethal overlap extends beyond the movement capsule. Never teleport into a catch.
        if (PlayerBody && KillTrigger.IsValid() && PlayerBody->OverlapComponent(
            Destination + (KillTrigger->GetComponentLocation() - Ghost->GetActorLocation()),
            KillTrigger->GetComponentQuat(), KillTrigger->GetCollisionShape()))
        {
            continue;
        }

        FPathFindingQuery PathQuery(Ghost, *Data, Point.Location, Goal.Location);
        PathQuery.SetAllowPartialPaths(false);
        const FPathFindingResult Path = Nav->FindPathSync(Agent, PathQuery);
        if (!Path.IsSuccessful() || Path.IsPartial())
        {
            continue;
        }
        // A closed door can block a route baked into the school's static navigation mesh.
        const auto& Points = Path.Path->GetPathPoints();
        const FVector Lift(0.f, 0.f, HalfHeight);
        const FCollisionShape Clearance = FCollisionShape::MakeCapsule(
            Capsule->GetScaledCapsuleRadius(), HalfHeight - 10.f);
        FCollisionQueryParams RouteQuery(Query);
        RouteQuery.AddIgnoredActor(Player);
        bool bBlocked = false;
        for (int32 Index = 1; Index < Points.Num(); ++Index)
        {
            if (World->SweepTestByChannel(Points[Index - 1].Location + Lift,
                Points[Index].Location + Lift, FQuat::Identity, Channel, Clearance, RouteQuery, Response))
            {
                bBlocked = true;
                break;
            }
        }
        if (!bBlocked && Ghost->SetActorLocation(Destination, false, nullptr, ETeleportType::TeleportPhysics))
        {
            Ghost->GetCharacterMovement()->StopMovementImmediately();
            return true;
        }
    }
    return false;
}

void UKWGhostSight::ForwardCatch()
{
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(Observer.Get()))
    {
        Player->PlayerCaught(Cast<ACharacter>(GetOwner()));
    }
}
