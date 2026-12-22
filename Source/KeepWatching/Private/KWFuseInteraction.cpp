#include "KWFuseInteraction.h"
#include "KWGameInstance.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundCue.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
    constexpr float Reach = 250.f;
    constexpr float RepairSeconds = 5.f;
    const FName ObjectiveTag(TEXT("KW_Objectives"));
    const FName FlashlightTag(TEXT("KW_FlashlightPickup"));

    // The view eases in to the box on E, then keeps pushing in until the repair completes.
    constexpr float CloseUpBlendIn = 0.8f;
    constexpr float CloseUpBlendOut = 0.45f;
    constexpr float CloseUpStartFOV = 70.f;
    constexpr float CloseUpEndFOV = 48.f;
    constexpr float CloseUpFill = 0.8f; // Share of the screen the box fills when the repair completes.
    constexpr float RepairAudioStartDelay = 0.5f;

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

    FKWFuseFacing MeasureFuse(AActor& Box, const UWorld& World)
    {
        FKWFuseFacing Facing;
        const AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(&Box);
        const UStaticMeshComponent* Mesh = MeshActor ? MeshActor->GetStaticMeshComponent() : nullptr;
        const UStaticMesh* Asset = Mesh ? Mesh->GetStaticMesh() : nullptr;
        if (!Asset)
        {
            Facing.Center = Box.GetActorLocation();
            return Facing;
        }

        const FTransform& Transform = Mesh->GetComponentTransform();
        const FBox Local = Asset->GetBoundingBox();
        const FVector Half = Local.GetExtent() * Transform.GetScale3D().GetAbs();
        Facing.Center = Transform.TransformPosition(Local.GetCenter());

        // The most vertical mesh axis is the height. Of the other two, the thinner one runs
        // through the door and out the back, whichever way the mesh was imported or rotated.
        const FVector Axes[3] = { Transform.GetUnitAxis(EAxis::X), Transform.GetUnitAxis(EAxis::Y),
                                  Transform.GetUnitAxis(EAxis::Z) };
        int32 Up = 0;
        for (int32 Axis = 1; Axis < 3; ++Axis)
        {
            if (FMath::Abs(Axes[Axis].Z) > FMath::Abs(Axes[Up].Z))
            {
                Up = Axis;
            }
        }
        const int32 A = (Up + 1) % 3;
        const int32 B = (Up + 2) % 3;
        const int32 Depth = Half[A] <= Half[B] ? A : B;
        Facing.HalfHeight = Half[Up];
        Facing.HalfDepth = Half[Depth];
        Facing.HalfWidth = Half[Depth == A ? B : A];
        Facing.Front = Axes[Depth].GetSafeNormal2D();

        // A wall-mounted box has its back against the wall, so the door is on the open side.
        // A free-standing box (or one boxed in on both sides) can be used from either face.
        FCollisionQueryParams Query(SCENE_QUERY_STAT(KWFuseFacing), false, &Box);
        const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
        const float Probe = Facing.HalfDepth + 40.f;
        const bool bFrontBlocked = World.LineTraceTestByObjectType(
            Facing.Center, Facing.Center + Facing.Front * Probe, Walls, Query);
        const bool bBackBlocked = World.LineTraceTestByObjectType(
            Facing.Center, Facing.Center - Facing.Front * Probe, Walls, Query);
        if (bFrontBlocked == bBackBlocked)
        {
            Facing.bTwoSided = true;
        }
        else if (bFrontBlocked)
        {
            Facing.Front = -Facing.Front;
        }
        return Facing;
    }
}

bool KWFuseView::IsInFront(const FVector& Front, bool bTwoSided, const FVector& ToPawn)
{
    constexpr float MinFacing = 0.64f; // About 50 degrees either side of straight on.
    if (Front.IsNearlyZero())
    {
        return true;
    }
    const float Facing = FVector::DotProduct(Front, ToPawn);
    return (bTwoSided ? FMath::Abs(Facing) : Facing) >= MinFacing;
}

float KWFuseView::CloseUpDistance(float HalfWidth, float HalfHeight, float FOV, float Aspect, float Fill)
{
    const float TanX = FMath::Tan(FMath::DegreesToRadians(FOV * 0.5f));
    const float TanY = TanX / FMath::Max(Aspect, 0.1f);
    return FMath::Max(HalfWidth / (Fill * TanX), HalfHeight / (Fill * TanY));
}

float KWFlashlightBattery::Drain(float RemainingSeconds, float DeltaSeconds, bool bLightOn)
{
    if (!bLightOn || DeltaSeconds <= 0.f)
    {
        return FMath::Max(0.f, RemainingSeconds);
    }
    return FMath::Max(0.f, RemainingSeconds - DeltaSeconds);
}

float KWFlashlightBattery::Percent(float RemainingSeconds, float DurationSeconds)
{
    if (DurationSeconds <= 0.f)
    {
        return 0.f;
    }
    return FMath::Clamp(RemainingSeconds / DurationSeconds, 0.f, 1.f);
}

float KWFlashlightBattery::MappedFillPercent(float BatteryPercent, float MinU, float MaxU, bool bRightToLeft)
{
    const float Clamped = FMath::Clamp(BatteryPercent, 0.f, 1.f);
    if (Clamped <= 0.f)
    {
        return 0.f;
    }
    const float Start = bRightToLeft ? (1.f - MaxU) : MinU;
    const float End = bRightToLeft ? (1.f - MinU) : MaxU;
    return FMath::Clamp(FMath::Lerp(Start, End, Clamped), 0.f, 1.f);
}

UKWFuseInteraction::UKWFuseInteraction()
{
    static ConstructorHelpers::FObjectFinder<USoundCue> GeneratorCue(
        TEXT("/Game/KeepWatchingArt/Audio/KW-generator-running_Cue.KW-generator-running_Cue"));
    GeneratorRunningCue = GeneratorCue.Object;
    static ConstructorHelpers::FObjectFinder<USoundBase> GenFixSound(
        TEXT("/Game/KeepWatchingArt/Audio/KW-genfix_Cue.KW-genfix_Cue"));
    RepairLoopSound = GenFixSound.Object;
}

const FKWFuseFacing& UKWFuseInteraction::GetFacing(AActor& Box) const
{
    if (const FKWFuseFacing* Known = FacingByBox.Find(&Box))
    {
        return *Known;
    }
    return FacingByBox.Add(&Box, MeasureFuse(Box, *GetWorld()));
}

void UKWFuseInteraction::InitializeFlashlight(APawn& Pawn)
{
    GroundFlashlight.Reset();
    GroundBeam.Reset();
    FlashlightMesh.Reset();
    FlashlightLight.Reset();
    const UStaticMesh* PickupMesh = nullptr;
    for (TActorIterator<AStaticMeshActor> It(Pawn.GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(FlashlightTag))
        {
            GroundFlashlight = *It;
            PickupMesh = It->GetStaticMeshComponent()->GetStaticMesh();
            // Ground_Flash_Spotlight is a separate actor attached to the tagged pickup.
            TArray<AActor*> AttachedActors;
            It->GetAttachedActors(AttachedActors);
            for (AActor* Attached : AttachedActors)
            {
                if (USpotLightComponent* Beam = Attached->FindComponentByClass<USpotLightComponent>())
                {
                    GroundBeam = Beam;
                    break;
                }
            }
            break;
        }
    }
    if (!PickupMesh)
    {
        return;
    }

    TInlineComponentArray<UStaticMeshComponent*> Meshes(&Pawn);
    for (UStaticMeshComponent* Mesh : Meshes)
    {
        const UCameraComponent* Camera = Cast<UCameraComponent>(Mesh->GetAttachParent());
        if (Mesh->GetStaticMesh() != PickupMesh || !Camera)
        {
            continue;
        }

        FlashlightMesh = Mesh;
        Mesh->SetHiddenInGame(!bFlashlightPickedUp);
        if (!bFlashlightPickedUp)
        {
            FlashlightBatteryRemaining = FMath::Max(0.f, FlashlightBatteryDuration);
        }
        TInlineComponentArray<USpotLightComponent*> Lights(&Pawn);
        for (USpotLightComponent* Light : Lights)
        {
            if (Light->GetAttachParent() == Camera)
            {
                FlashlightLight = Light;
                Light->SetHiddenInGame(bFlashlightSuppressed || !bFlashlightPickedUp || IsFlashlightDepleted());
                Light->SetVisibility(false);
                break;
            }
        }
        break;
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
    if (Target == GroundFlashlight.Get())
    {
        return !bFlashlightPickedUp && FlashlightMesh.IsValid() ? Target : nullptr;
    }
    if (IsGreyboxFuse(*Target))
    {
        // Only usable while standing in front of the door, not from the side or behind.
        const FKWFuseFacing& Facing = GetFacing(*Target);
        const FVector ToPawn = (Pawn->GetActorLocation() - Facing.Center).GetSafeNormal2D();
        const bool bInFront = KWFuseView::IsInFront(Facing.Front, Facing.bTwoSided, ToPawn);
        return bInFront && ProgressByBox.FindRef(Target) < 1.f ? Target : nullptr;
    }
    return CanUseRepairInterface(*Target) ? Target : nullptr;
}

void UKWFuseInteraction::Update(APlayerController& Player, float DeltaSeconds)
{
    UpdateFlashlightBattery(DeltaSeconds);
    FeedbackSeconds = FMath::Max(0.f, FeedbackSeconds - DeltaSeconds);
    if (ShowPawnIn > 0.f)
    {
        ShowPawnIn -= DeltaSeconds;
        if (ShowPawnIn <= 0.f)
        {
            ShowPawnMeshes();
        }
    }
    if (RepairAudioDelay >= 0.f)
    {
        RepairAudioDelay -= DeltaSeconds;
        if (RepairAudioDelay <= 0.f)
        {
            RepairAudioDelay = -1.f;
            if (AActor* Box = Held.Get())
            {
                PlayRepairAudio(*Box);
            }
        }
    }

    if (Held.IsValid() && IsGreyboxFuse(*Held.Get()))
    {
        // The close-up locks look and movement, so only releasing E, pausing or being
        // caught ends this hold. Skip the aim trace while the camera is away from the eye.
        float& Progress = ProgressByBox.FindOrAdd(Held);
        Progress = FMath::Min(1.f, Progress + DeltaSeconds / RepairSeconds);
        if (ACameraActor* Camera = CloseUpCamera.Get())
        {
            Camera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(CloseUpStartFOV, CloseUpEndFOV, Progress));
        }
        if (Progress >= 1.f)
        {
            AStaticMeshActor* Repaired = Cast<AStaticMeshActor>(Held.Get());
            Held.Reset();
            Focus.Reset();
            StopRepairAudio();
            EndCloseUp();
            ++RepairedCount;
            FeedbackSeconds = HasRestoredPower() ? 4.f : 1.25f;
            UGameplayStatics::SpawnSoundAttached(GeneratorRunningCue, Repaired->GetStaticMeshComponent(), NAME_None,
                GetFacing(*Repaired).Center, EAttachLocation::KeepWorldPosition, true);
            if (UKWGameInstance* Game = Player.GetGameInstance<UKWGameInstance>())
            {
                // The Level Blueprint lights each box up from here.
                Game->OnFuseRepaired.Broadcast(Repaired);
                if (RepairedCount == RequiredBoxes)
                {
                    Game->OnPowerRestored.Broadcast();
                }
            }
        }
        return;
    }

    AActor* Target = FindTarget(Player);
    if (Focus.Get() != Target)
    {
        Release(true);
        Focus = Target;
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
    if (HasFlashlightPrompt())
    {
        bFlashlightPickedUp = true;
        FlashlightBatteryRemaining = FMath::Max(0.f, FlashlightBatteryDuration);
        FlashlightMesh->SetHiddenInGame(false);
        if (USpotLightComponent* Light = FlashlightLight.Get())
        {
            Light->SetHiddenInGame(bFlashlightSuppressed || IsFlashlightDepleted());
            Light->SetVisibility(false);
        }
        TArray<AActor*> AttachedActors;
        Target->GetAttachedActors(AttachedActors);
        for (AActor* Attached : AttachedActors)
        {
            Attached->SetActorHiddenInGame(true);
        }
        Target->SetActorEnableCollision(false);
        Target->SetActorHiddenInGame(true);
        Focus.Reset();
        return;
    }
    Held = Target;
    if (IsGreyboxFuse(*Target))
    {
        BeginCloseUp(Player, *Target);
    }
    else
    {
        // FirstPersonCharacter on the repair branch already dispatches raw E to this target.
        // Leave its press (and its progress HUD) in charge when that graph is present.
        bPawnOwnsHold = Player.GetPawn()->FindFunction(TEXT("TraceInteract")) != nullptr;
        if (!bPawnOwnsHold)
        {
            Target->ProcessEvent(Target->FindFunctionChecked(TEXT("StartInteract")), nullptr);
        }
    }
    StartRepairAudio();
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
    StopRepairAudio();
    EndCloseUp();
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

void UKWFuseInteraction::SetFlashlightSuppressed(bool bSuppressed)
{
    // The pawn Blueprint owns the visibility switch. Mask its output independently.
    bFlashlightSuppressed = bSuppressed;
    if (USpotLightComponent* Light = FlashlightLight.Get())
    {
        Light->SetHiddenInGame(bSuppressed || !bFlashlightPickedUp || IsFlashlightDepleted());
    }
    if (USpotLightComponent* Beam = GroundBeam.Get())
    {
        if (bSuppressed)
        {
            bGroundBeamWasHidden = Beam->bHiddenInGame;
        }
        Beam->SetHiddenInGame(bSuppressed || bGroundBeamWasHidden);
    }
}

const USpotLightComponent* UKWFuseInteraction::GetActiveFlashlight() const
{
    if (bFlashlightPickedUp && IsFlashlightDepleted())
    {
        return nullptr;
    }
    if (!bFlashlightPickedUp && (!GroundFlashlight.IsValid() || GroundFlashlight->IsHidden()))
    {
        return nullptr;
    }
    const USpotLightComponent* Light = bFlashlightPickedUp ? FlashlightLight.Get() : GroundBeam.Get();
    return Light && Light->IsVisible() && !Light->bHiddenInGame && !Light->GetOwner()->IsHidden() ? Light : nullptr;
}

float UKWFuseInteraction::GetFlashlightBatteryPercent() const
{
    return KWFlashlightBattery::Percent(FlashlightBatteryRemaining, FlashlightBatteryDuration);
}

void UKWFuseInteraction::UpdateFlashlightBattery(float DeltaSeconds)
{
    if (!bFlashlightPickedUp)
    {
        return;
    }

    USpotLightComponent* Light = FlashlightLight.Get();
    if (FlashlightBatteryRemaining <= 0.f)
    {
        FlashlightBatteryRemaining = 0.f;
        if (Light)
        {
            if (Light->IsVisible())
            {
                Light->SetVisibility(false);
            }
            if (!Light->bHiddenInGame)
            {
                Light->SetHiddenInGame(true);
            }
        }
        return;
    }

    const bool bLightOn = Light && Light->IsVisible() && !Light->bHiddenInGame;
    FlashlightBatteryRemaining = KWFlashlightBattery::Drain(FlashlightBatteryRemaining, DeltaSeconds, bLightOn);
    if (FlashlightBatteryRemaining <= 0.f && Light)
    {
        Light->SetVisibility(false);
        Light->SetHiddenInGame(true);
    }
}

void UKWFuseInteraction::BeginCloseUp(APlayerController& Player, AActor& Box)
{
    APawn* Pawn = Player.GetPawn();
    UWorld* World = GetWorld();
    if (!Pawn || !World)
    {
        return;
    }

    // Look at the door from the side the player is standing on.
    const FKWFuseFacing& Facing = GetFacing(Box);
    const FVector ToPawn = (Pawn->GetActorLocation() - Facing.Center).GetSafeNormal2D();
    FVector Front = Facing.Front.IsNearlyZero() ? ToPawn : Facing.Front;
    if (Facing.bTwoSided && FVector::DotProduct(Front, ToPawn) < 0.f)
    {
        Front = -Front;
    }
    if (Front.IsNearlyZero())
    {
        return;
    }

    int32 ViewWidth = 0;
    int32 ViewHeight = 0;
    Player.GetViewportSize(ViewWidth, ViewHeight);
    const float Aspect = ViewHeight > 0 ? float(ViewWidth) / ViewHeight : 16.f / 9.f;
    const float Fit = KWFuseView::CloseUpDistance(Facing.HalfWidth, Facing.HalfHeight, CloseUpEndFOV, Aspect, CloseUpFill);
    float Distance = Facing.HalfDepth + FMath::Clamp(Fit, 25.f, 250.f);

    // Keep the lens in front of anything standing between the door and the camera spot.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(KWFuseCloseUp), false, &Box);
    Query.AddIgnoredActor(Pawn);
    FHitResult Hit;
    const FVector Door = Facing.Center + Front * Facing.HalfDepth;
    if (World->LineTraceSingleByChannel(Hit, Door, Facing.Center + Front * Distance, ECC_Visibility, Query))
    {
        Distance = Facing.HalfDepth + FMath::Max(15.f, Hit.Distance - 10.f);
    }
    const FVector Location = Facing.Center + Front * Distance;
    const FRotator Rotation = (-Front).Rotation();

    ACameraActor* Camera = CloseUpCamera.Get();
    if (!Camera)
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Spawn.ObjectFlags |= RF_Transient;
        Camera = World->SpawnActor<ACameraActor>(Location, Rotation, Spawn);
        if (!Camera)
        {
            return;
        }
        CloseUpCamera = Camera;
    }
    Camera->SetActorLocationAndRotation(Location, Rotation);
    UCameraComponent* Lens = Camera->GetCameraComponent();
    Lens->bConstrainAspectRatio = false;
    Lens->SetFieldOfView(FMath::Lerp(CloseUpStartFOV, CloseUpEndFOV, ProgressByBox.FindRef(&Box)));
    TArray<UCameraComponent*> Eyes;
    Pawn->GetComponents<UCameraComponent>(Eyes);
    for (const UCameraComponent* Eye : Eyes)
    {
        if (Eye->IsActive())
        {
            // Keep the level's look (exposure, grading) the same as the player's own camera.
            Lens->PostProcessSettings = Eye->PostProcessSettings;
            Lens->PostProcessBlendWeight = Eye->PostProcessBlendWeight;
            break;
        }
    }

    // Lock the view on the box: no looking around for the ghost while repairing.
    Pawn->DisableInput(&Player);
    if (UPawnMovementComponent* Movement = Pawn->GetMovementComponent())
    {
        Movement->StopMovementImmediately();
    }
    // The camera can end up behind the player's eye, so hide the arms and gun meanwhile.
    ShowPawnIn = 0.f;
    if (HiddenMeshes.Num() == 0)
    {
        TArray<UMeshComponent*> Meshes;
        Pawn->GetComponents<UMeshComponent>(Meshes);
        for (UMeshComponent* Mesh : Meshes)
        {
            if (!Mesh->bHiddenInGame)
            {
                Mesh->SetHiddenInGame(true);
                HiddenMeshes.Add(Mesh);
            }
        }
    }
    LockedPawn = Pawn;
    CloseUpPlayer = &Player;
    Player.SetViewTargetWithBlend(Camera, CloseUpBlendIn, VTBlend_EaseInOut, 2.f);
}

void UKWFuseInteraction::EndCloseUp()
{
    APlayerController* Player = CloseUpPlayer.Get();
    if (!Player)
    {
        return;
    }
    APawn* Pawn = LockedPawn.Get();
    if (Pawn)
    {
        Pawn->EnableInput(Player);
    }
    Player->SetViewTargetWithBlend(Pawn ? Pawn : Player->GetPawn(), CloseUpBlendOut, VTBlend_EaseInOut, 2.f);
    // Bring the arms back once the view is home, so they never float in front of the lens.
    ShowPawnIn = CloseUpBlendOut;
    CloseUpPlayer.Reset();
    LockedPawn.Reset();
}

void UKWFuseInteraction::StartRepairAudio()
{
    StopRepairAudio();
    if (RepairLoopSound)
    {
        RepairAudioDelay = RepairAudioStartDelay;
    }
}

void UKWFuseInteraction::PlayRepairAudio(AActor& Box)
{
    if (!RepairLoopSound)
    {
        return;
    }
    USceneComponent* AttachTo = Box.GetRootComponent();
    FVector Location = Box.GetActorLocation();
    if (const AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(&Box))
    {
        AttachTo = MeshActor->GetStaticMeshComponent();
        Location = GetFacing(Box).Center;
    }
    if (AttachTo)
    {
        RepairAudio = UGameplayStatics::SpawnSoundAttached(
            RepairLoopSound, AttachTo, NAME_None, Location,
            EAttachLocation::KeepWorldPosition, true, 1.f, 1.f, 0.f, nullptr, nullptr, true);
    }
}

void UKWFuseInteraction::StopRepairAudio()
{
    RepairAudioDelay = -1.f;
    if (UAudioComponent* Audio = RepairAudio.Get())
    {
        Audio->FadeOut(0.08f, 0.f);
    }
    RepairAudio.Reset();
}

void UKWFuseInteraction::ShowPawnMeshes()
{
    for (const TWeakObjectPtr<UMeshComponent>& Mesh : HiddenMeshes)
    {
        if (UMeshComponent* Shown = Mesh.Get())
        {
            Shown->SetHiddenInGame(false);
        }
    }
    HiddenMeshes.Reset();
}
