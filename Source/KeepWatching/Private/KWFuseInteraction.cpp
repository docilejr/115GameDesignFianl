#include "KWFuseInteraction.h"
#include "KWGameInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
    constexpr float Reach = 250.f;
    constexpr float RepairSeconds = 5.f;
    const FName ObjectiveTag(TEXT("KW_Objectives"));

    // Camera focus while repairing: narrow the view onto the box so the ghost is hard to keep in frame.
    constexpr float FocusFov = 50.f;
    constexpr float FocusSpeed = 9.f;  // Fast at first, then eases in (FInterpTo).
    constexpr float AimSpeed = 10.f;
    // Stand square: its near edge sits this far in front of the box face.
    constexpr float ZoneGap = 25.f;
    // How far to probe behind/in front of the box to tell the wall side from the open side.
    constexpr float WallProbe = 80.f;

    bool IsGreyboxFuse(const AActor& Actor)
    {
        return Actor.GetClass() == AStaticMeshActor::StaticClass() && Actor.ActorHasTag(ObjectiveTag);
    }

    bool HasRepairInterface(AActor& Actor)
    {
        return Actor.FindFunction(TEXT("CanInteract")) && Actor.FindFunction(TEXT("StartInteract"))
            && Actor.FindFunction(TEXT("StopInteract"));
    }

    // The optional BPI_Interactable from the repair branch has a single bool output.
    // Resolve it on the hit actor so the original school map has no dependency on that asset.
    bool CanUseRepairInterface(AActor& Actor)
    {
        UFunction* CanUse = Actor.FindFunction(TEXT("CanInteract"));
        UBoolProperty* Result = CanUse ? FindField<UBoolProperty>(CanUse, TEXT("bCanInteract")) : nullptr;
        if (!Result || !HasRepairInterface(Actor))
        {
            return false;
        }
        FStructOnScope Params(CanUse);
        Actor.ProcessEvent(CanUse, Params.GetStructMemory());
        return Result->GetPropertyValue_InContainer(Params.GetStructMemory());
    }
}

bool KWFuseZone::FStandZone::Contains(const FVector& Location) const
{
    const FVector Offset = Location - Center;
    return FMath::Abs(FVector::DotProduct(Offset, Forward)) <= HalfDepth
        && FMath::Abs(FVector::DotProduct(Offset, Right)) <= HalfWidth
        && FMath::Abs(Offset.Z) <= 250.f;
}

KWFuseZone::FStandZone KWFuseZone::MakeZone(const FVector& BoxCenter, const FVector& Front, float BoxHalfDepth)
{
    FStandZone Zone;
    Zone.Forward = FVector(Front.X, Front.Y, 0.f).GetSafeNormal();
    if (Zone.Forward.IsNearlyZero())
    {
        Zone.Forward = FVector::ForwardVector;
    }
    Zone.Right = FVector::CrossProduct(FVector::UpVector, Zone.Forward);
    Zone.Center = BoxCenter + Zone.Forward * (BoxHalfDepth + ZoneGap + Zone.HalfDepth);
    Zone.FocusPoint = BoxCenter;
    return Zone;
}

UKWFuseInteraction::UKWFuseInteraction()
{
    // Hard references so the marker assets are cooked into packaged builds.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    MarkerMesh = Plane.Object;
    MarkerMaterial = Material.Object;
}

const KWFuseZone::FStandZone* UKWFuseInteraction::GetZone(AActor& Box)
{
    if (const KWFuseZone::FStandZone* Cached = Zones.Find(&Box))
    {
        return Cached;
    }
    const UStaticMeshComponent* Mesh = Box.FindComponentByClass<UStaticMeshComponent>();
    if (!Mesh)
    {
        return nullptr;
    }

    // The thinner horizontal side of the mesh is its depth: the front and back faces sit along it.
    const FTransform& Transform = Mesh->GetComponentTransform();
    const FBox Local = Mesh->CalcBounds(FTransform::Identity).GetBox();
    const FVector Extent = Local.GetExtent() * Transform.GetScale3D().GetAbs();
    const bool bDepthIsX = Extent.X <= Extent.Y;
    const FVector Axis = Transform.GetUnitAxis(bDepthIsX ? EAxis::X : EAxis::Y);
    const float HalfDepth = bDepthIsX ? Extent.X : Extent.Y;
    const FVector Center = Transform.TransformPosition(Local.GetCenter());

    // The back is against a wall; the front is the side with open floor space.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(KWFuseZone), false, &Box);
    if (LastPlayer.IsValid() && LastPlayer->GetPawn())
    {
        Query.AddIgnoredActor(LastPlayer->GetPawn());
    }
    const auto OpenDistance = [&](const FVector& Direction)
    {
        const FVector Start = Center + Direction * (HalfDepth + 2.f);
        FHitResult Hit;
        return GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * WallProbe, ECC_Visibility, Query)
            ? Hit.Distance : WallProbe;
    };
    const FVector Front = OpenDistance(Axis) >= OpenDistance(-Axis) ? Axis : -Axis;
    return &Zones.Add(&Box, KWFuseZone::MakeZone(Center, Front, HalfDepth));
}

void UKWFuseInteraction::PlaceMarkers()
{
    bMarkersPlaced = true;
    if (!MarkerMesh)
    {
        return;
    }
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Box = *It;
        if (!IsGreyboxFuse(*Box) && !HasRepairInterface(*Box))
        {
            continue;
        }
        const KWFuseZone::FStandZone* Zone = GetZone(*Box);
        if (!Zone)
        {
            continue;
        }

        // Drop the square onto the floor under the zone.
        FVector Location = Zone->Center;
        FHitResult Floor;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(KWFuseMarker), false, Box);
        if (GetWorld()->LineTraceSingleByChannel(Floor, Location, Location - FVector(0.f, 0.f, 400.f),
            ECC_Visibility, Query))
        {
            Location.Z = Floor.ImpactPoint.Z + 1.f;
        }

        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FRotator Rotation = FRotationMatrix::MakeFromXZ(Zone->Forward, FVector::UpVector).Rotator();
        AStaticMeshActor* Marker = GetWorld()->SpawnActor<AStaticMeshActor>(Location, Rotation, Spawn);
        if (!Marker)
        {
            continue;
        }
        Marker->SetMobility(EComponentMobility::Movable);
        UStaticMeshComponent* Mesh = Marker->GetStaticMeshComponent();
        Mesh->SetStaticMesh(MarkerMesh);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        // The engine plane is 100 x 100 units.
        Marker->SetActorScale3D(FVector(Zone->HalfDepth / 50.f, Zone->HalfWidth / 50.f, 1.f));
        if (MarkerMaterial)
        {
            UMaterialInstanceDynamic* Color = UMaterialInstanceDynamic::Create(MarkerMaterial, Marker);
            Color->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.55f, 0.08f));
            Mesh->SetMaterial(0, Color);
        }
        Markers.Add(Box, Marker);
    }
}

void UKWFuseInteraction::RemoveMarker(AActor& Box)
{
    TWeakObjectPtr<AActor> Marker;
    if (Markers.RemoveAndCopyValue(&Box, Marker) && Marker.IsValid())
    {
        Marker->Destroy();
    }
}

AActor* UKWFuseInteraction::FindTarget(APlayerController& Player)
{
    bNeedsStandZone = false;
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
    const bool bUsable = IsGreyboxFuse(*Target)
        ? ProgressByBox.FindRef(Target) < 1.f
        : CanUseRepairInterface(*Target);
    if (!bUsable)
    {
        return nullptr;
    }

    // Only usable from the square in front of the box, so the player has to face it (and turn from the ghost).
    const KWFuseZone::FStandZone* Zone = GetZone(*Target);
    if (Zone && !Zone->Contains(Pawn->GetActorLocation()))
    {
        bNeedsStandZone = true;
        return nullptr;
    }
    return Target;
}

void UKWFuseInteraction::Update(APlayerController& Player, float DeltaSeconds)
{
    LastPlayer = &Player;
    if (!bMarkersPlaced)
    {
        PlaceMarkers();
    }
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
            RemoveMarker(*Held.Get());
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

    // Blueprint fuse boxes finish on their own; clear their squares once they report repaired.
    for (auto It = Markers.CreateIterator(); It; ++It)
    {
        AActor* Box = It.Key().Get();
        if (Box && !IsGreyboxFuse(*Box) && !CanUseRepairInterface(*Box))
        {
            if (It.Value().IsValid())
            {
                It.Value()->Destroy();
            }
            It.RemoveCurrent();
        }
    }

    UpdateCameraFocus(Player, DeltaSeconds);
}

void UKWFuseInteraction::UpdateCameraFocus(APlayerController& Player, float DeltaSeconds)
{
    AActor* Box = Held.Get();
    FocusAlpha = FMath::FInterpTo(FocusAlpha, Box ? 1.f : 0.f, DeltaSeconds, FocusSpeed);
    if (!Box && FocusAlpha < 0.01f)
    {
        ResetCameraFocus();
        return;
    }

    if (APlayerCameraManager* Camera = Player.PlayerCameraManager)
    {
        if (!bFovLocked)
        {
            BaseFov = Camera->GetFOVAngle();
            bFovLocked = true;
        }
        Camera->SetFOV(FMath::Lerp(BaseFov, FocusFov, FocusAlpha));
    }

    // Hold the view on the box: this runs after mouse input, so looking away is not possible while repairing.
    if (Box)
    {
        if (const KWFuseZone::FStandZone* Zone = GetZone(*Box))
        {
            FVector Eye;
            FRotator View;
            Player.GetPlayerViewPoint(Eye, View);
            const FRotator Desired = (Zone->FocusPoint - Eye).Rotation();
            Player.SetControlRotation(FMath::RInterpTo(Player.GetControlRotation(), Desired, DeltaSeconds, AimSpeed));
        }
    }
}

void UKWFuseInteraction::ResetCameraFocus()
{
    FocusAlpha = 0.f;
    if (bFovLocked && LastPlayer.IsValid() && LastPlayer->PlayerCameraManager)
    {
        LastPlayer->PlayerCameraManager->UnlockFOV();
    }
    bFovLocked = false;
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
    bNeedsStandZone = false;
    ResetCameraFocus();
}

float UKWFuseInteraction::GetProgress() const
{
    return ProgressByBox.FindRef(Focus);
}
