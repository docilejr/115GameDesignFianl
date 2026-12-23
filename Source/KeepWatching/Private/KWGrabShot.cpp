#include "KWPlayerController.h"
#include "KWFuseInteraction.h"
#include "SKWOverlay.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Containers/Ticker.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundCue.h"

namespace
{
    constexpr float CameraBlendTime = 0.3f;
    constexpr float CameraFrameRate = 30.f;
    constexpr float BlurBlendTime = 0.5f;
    constexpr float GrabBlurStrength = 6.f;
    constexpr float FadeTime = 0.35f;

    struct FGrabCameraFrame
    {
        FVector Location;
        FVector Forward;
        FVector Up;
        float FOV;

        FQuat GetRotation() const
        {
            return FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
        }
    };

    const FGrabCameraFrame CameraFrames[] =
    {
#include "KWGrabCameraFrames.inl"
    };

    constexpr int32 LastCameraFrame = UE_ARRAY_COUNT(CameraFrames) - 1;
    constexpr float TakeDuration = LastCameraFrame / CameraFrameRate;
}

struct FKWGrabShot
{
    FMinimalViewInfo InitialView;
    FTransform ShotToWorld;
    TWeakObjectPtr<USkeletalMeshComponent> Body;
    float Time = 0.f;

    void Start(ACharacter& Catcher, UAnimSequence* Sequence)
    {
        FVector Forward = (Catcher.GetActorLocation() - InitialView.Location).GetSafeNormal2D();
        if (Forward.IsNearlyZero())
        {
            Forward = FRotator(0.f, InitialView.Rotation.Yaw, 0.f).Vector();
        }

        // Place both FBX tracks together at the player's eye, facing the catch.
        const FGrabCameraFrame& FirstFrame = CameraFrames[0];
        const float YawDelta = Forward.Rotation().Yaw - FirstFrame.Forward.Rotation().Yaw;
        const FQuat Yaw = FRotator(0.f, YawDelta, 0.f).Quaternion();
        ShotToWorld = FTransform(Yaw, InitialView.Location - Yaw.RotateVector(FirstFrame.Location));

        USkeletalMeshComponent* Mesh = Catcher.GetMesh();
        if (!Mesh || !Mesh->SkeletalMesh || !Sequence ||
            Mesh->SkeletalMesh->Skeleton != Sequence->GetSkeleton())
        {
            UE_LOG(LogTemp, Warning, TEXT("KW Grab: missing catch sequence or incompatible ghost skeleton."));
            return;
        }

        USkeletalMeshComponent* ShotMesh = NewObject<USkeletalMeshComponent>(&Catcher);
        ShotMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ShotMesh->SetGenerateOverlapEvents(false);
        ShotMesh->SetSkeletalMesh(Mesh->SkeletalMesh);
        ShotMesh->SetWorldTransform(ShotToWorld);
        ShotMesh->SetCastShadow(false);
        ShotMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
        {
            ShotMesh->SetMaterial(Slot, Mesh->GetMaterial(Slot));
        }
        ShotMesh->RegisterComponent();
        ShotMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        ShotMesh->SetAnimation(Sequence);
        ShotMesh->SetComponentTickEnabled(false);
        Body = ShotMesh;
        Animate();
        Mesh->SetVisibility(false);

        // Fill the face from near the camera with a broad, low-glare light.
        UPointLightComponent* Fill = NewObject<UPointLightComponent>(&Catcher);
        Fill->SetMobility(EComponentMobility::Movable);
        Fill->SetCastShadows(false);
        const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
        Fill->SetWorldLocation(InitialView.Location - Right * 10.f + FVector::UpVector * 24.f);
        Fill->SetAttenuationRadius(170.f);
        Fill->SetSourceRadius(20.f);
        Fill->SetSoftSourceRadius(30.f);
        Fill->SetSpecularScale(0.25f);
        Fill->SetIntensity(18.f);
        Fill->SetLightColor(FLinearColor(0.86f, 0.92f, 1.f));
        Fill->RegisterComponent();
    }

    void Animate() const
    {
        if (USkeletalMeshComponent* ShotMesh = Body.Get())
        {
            // The world is paused, so evaluate at the same explicit time as the camera.
            ShotMesh->SetPosition(FMath::Min(Time, TakeDuration), false);
            ShotMesh->TickAnimation(0.f, false);
            ShotMesh->RefreshBoneTransforms();
        }
    }

    void GetCamera(FMinimalViewInfo& View) const
    {
        const float Frame = FMath::Min(Time, TakeDuration) * CameraFrameRate;
        const int32 Start = FMath::Min(FMath::FloorToInt(Frame), LastCameraFrame);
        const FGrabCameraFrame& A = CameraFrames[Start];
        const FGrabCameraFrame& B = CameraFrames[FMath::Min(Start + 1, LastCameraFrame)];
        const float Fraction = FMath::Clamp(Frame - Start, 0.f, 1.f);
        const FVector Location = ShotToWorld.TransformPosition(FMath::Lerp(A.Location, B.Location, Fraction));
        const FQuat Rotation = ShotToWorld.TransformRotation(FQuat::Slerp(A.GetRotation(), B.GetRotation(), Fraction));
        const float Blend = FMath::SmoothStep(0.f, CameraBlendTime, Time);

        View = InitialView;
        View.Location = FMath::Lerp(InitialView.Location, Location, Blend);
        View.Rotation = FQuat::Slerp(InitialView.Rotation.Quaternion(), Rotation, Blend).Rotator();
        View.FOV = FMath::Lerp(InitialView.FOV, FMath::Lerp(A.FOV, B.FOV, Fraction), Blend);
    }
};

void AKWPlayerController::PlayerCaught(ACharacter* Catcher)
{
    if (!Overlay.IsValid() || Screen != EKWScreen::Playing || !IsValid(Catcher))
    {
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("KW Grab: starting FBX catch by %s"), *Catcher->GetName());
    Grab = MakeShared<FKWGrabShot>();
    if (PlayerCameraManager)
    {
        Grab->InitialView = PlayerCameraManager->GetCameraCachePOV();
    }
    Super::GetPlayerViewPoint(Grab->InitialView.Location, Grab->InitialView.Rotation);
    Screen = EKWScreen::Grabbing;
    Interaction->LeaveGameplay();
    FlushPressedKeys();
    SetPause(true);
    // Play as a UI sound so the laugh continues through the paused grab shot.
    UGameplayStatics::PlaySound2D(this, GhostCatchCue);
    if (AHUD* GameHUD = GetHUD())
    {
        GameHUD->bShowHUD = false;
    }
    if (APawn* Victim = GetPawn())
    {
        if (USpotLightComponent* Flashlight = Victim->FindComponentByClass<USpotLightComponent>())
        {
            Flashlight->SetVisibility(false);
        }
        Victim->SetActorHiddenInGame(true);
        Victim->DisableInput(this);
    }
    Overlay->Show(Screen);
    Grab->Start(*Catcher, GhostCatchSequence);
    if (PlayerCameraManager)
    {
        PlayerCameraManager->UpdateCamera(0.f);
    }
    GrabTicker = FTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &AKWPlayerController::TickGrab));
}

bool AKWPlayerController::TickGrab(float DeltaSeconds)
{
    if (!Grab || !Overlay.IsValid() || Screen != EKWScreen::Grabbing)
    {
        return false;
    }
    Grab->Time += DeltaSeconds;
    if (Grab->Time >= TakeDuration + FadeTime)
    {
        GrabTicker.Reset();
        UE_LOG(LogTemp, Display, TEXT("KW Grab: showing death menu"));
        SetScreen(EKWScreen::Caught);
        return false;
    }
    Grab->Animate();
    if (PlayerCameraManager)
    {
        PlayerCameraManager->UpdateCamera(0.f);
    }
    return true;
}

float AKWPlayerController::GetGrabBlurStrength() const
{
    return Grab ? GrabBlurStrength * FMath::SmoothStep(0.f, BlurBlendTime, Grab->Time) : 0.f;
}

float AKWPlayerController::GetGrabFade() const
{
    return Grab ? FMath::SmoothStep(TakeDuration, TakeDuration + FadeTime, Grab->Time) : 1.f;
}

bool AKWPlayerController::GetGrabCamera(FMinimalViewInfo& View) const
{
    if (!Grab || (Screen != EKWScreen::Grabbing && Screen != EKWScreen::Caught))
    {
        return false;
    }
    Grab->GetCamera(View);
    return true;
}

void AKWPlayerController::GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
    FMinimalViewInfo View;
    if (GetOpeningCamera(View) || GetGrabCamera(View))
    {
        OutLocation = View.Location;
        OutRotation = View.Rotation;
        return;
    }
    Super::GetPlayerViewPoint(OutLocation, OutRotation);
}
