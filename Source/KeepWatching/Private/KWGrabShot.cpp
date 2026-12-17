#include "KWPlayerController.h"
#include "KWFuseInteraction.h"
#include "SKWOverlay.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"

namespace
{
    constexpr float DeathMenuTime = 2.15f;

    // Rotate around the joint, keeping the skeleton's original bone lengths.
    void Reach(UPoseableMeshComponent& Body, FName Joint, FName Tip, FVector Target, float Weight)
    {
        if (Body.GetBoneIndex(Joint) == INDEX_NONE || Body.GetBoneIndex(Tip) == INDEX_NONE)
        {
            return;
        }
        const FTransform Start = Body.GetBoneTransformByName(Joint, EBoneSpaces::WorldSpace);
        const FVector End = Body.GetBoneLocationByName(Tip, EBoneSpaces::WorldSpace);
        const FQuat Turn = FQuat::FindBetweenVectors(End - Start.GetLocation(), Target - Start.GetLocation());
        const FQuat Pose = FQuat::Slerp(FQuat::Identity, Turn, Weight) * Start.GetRotation();
        Body.SetBoneRotationByName(Joint, Pose.Rotator(), EBoneSpaces::WorldSpace);
    }
}

struct FKWGrabShot
{
    FVector Eye;
    FRotator InitialView;
    FVector Face;
    FVector Forward;
    FVector Right;
    FVector BodyStart;
    TWeakObjectPtr<USkeletalMeshComponent> Source;
    TWeakObjectPtr<UPoseableMeshComponent> Double;
    float Time = 0.f;

    void Start(ACharacter& Catcher)
    {
        USkeletalMeshComponent* Mesh = Catcher.GetMesh();
        Forward = (Catcher.GetActorLocation() - Eye).GetSafeNormal2D();
        if (Forward.IsNearlyZero())
        {
            Forward = FRotator(0.f, InitialView.Yaw, 0.f).Vector();
        }
        Right = FVector::CrossProduct(FVector::UpVector, Forward);
        Face = Eye + Forward * 96.f;
        if (!Mesh || !Mesh->SkeletalMesh || Mesh->GetBoneIndex(TEXT("Head")) == INDEX_NONE)
        {
            Face = Catcher.GetActorLocation() + FVector::UpVector * 65.f;
            return;
        }

        // Freeze the original pose and animate a collision-free copy during the paused shot.
        UPoseableMeshComponent* Body = NewObject<UPoseableMeshComponent>(&Catcher);
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetSkeletalMesh(Mesh->SkeletalMesh);
        Body->SetCastShadow(false);
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
        {
            Body->SetMaterial(Slot, Mesh->GetMaterial(Slot));
        }
        const FQuat Facing = (-Forward).Rotation().Quaternion() * Catcher.GetActorQuat().Inverse();
        Body->SetWorldTransform(FTransform(Facing * Mesh->GetComponentQuat(),
            Mesh->GetComponentLocation(), Mesh->GetComponentTransform().GetScale3D()));
        Body->RegisterComponent();
        // Give the face a small local catch light even in unlit corridors.
        UPointLightComponent* Fill = NewObject<UPointLightComponent>(&Catcher);
        Fill->SetMobility(EComponentMobility::Movable);
        Fill->SetCastShadows(false);
        Fill->SetWorldLocation(Eye - Right * 22.f + FVector::UpVector * 20.f);
        Fill->SetAttenuationRadius(170.f);
        Fill->SetIntensity(42.f);
        Fill->SetLightColor(FLinearColor(0.66f, 0.82f, 1.f));
        Fill->RegisterComponent();
        Body->CopyPoseFromSkeletalComponent(Mesh);
        Body->RefreshBoneTransforms();
        BodyStart = Body->GetComponentLocation() + Face - Body->GetSocketLocation(TEXT("Head"));
        Body->SetWorldLocation(BodyStart);
        Mesh->SetVisibility(false);
        Source = Mesh;
        Double = Body;
    }

    void Animate()
    {
        UPoseableMeshComponent* Body = Double.Get();
        if (!Body || !Source.IsValid())
        {
            return;
        }
        const float Lunge = FMath::SmoothStep(0.41f, 0.86f, Time);
        const float Clasp = FMath::SmoothStep(0.69f, 0.98f, Time);
        Body->SetWorldLocation(BodyStart - Forward * (31.f * Lunge));
        Body->CopyPoseFromSkeletalComponent(Source.Get());
        for (int32 Side : {-1, 1})
        {
            const bool bLeft = Side > 0;
            const float Phase = Time - (bLeft ? 0.f : 0.075f);
            const FName Upper(bLeft ? TEXT("LeftArm") : TEXT("RightArm"));
            const FName Lower(bLeft ? TEXT("LeftForeArm") : TEXT("RightForeArm"));
            const FName Hand(bLeft ? TEXT("LeftHand") : TEXT("RightHand"));
            const FVector Elbow = Eye + Forward * 40.f + Right * (Side * 35.f) - FVector::UpVector * 21.f;
            const FVector Grip = Eye + Forward * 16.f + Right * (Side * (37.f - 24.f * Clasp))
                - FVector::UpVector * 7.f;
            Reach(*Body, Upper, Lower, Elbow, FMath::SmoothStep(0.14f, 0.72f, Phase));
            Reach(*Body, Lower, Hand, Grip, FMath::SmoothStep(0.25f, 0.84f, Phase));
        }
        Body->RefreshBoneTransforms();
    }
};

void AKWPlayerController::PlayerCaught(ACharacter* Catcher)
{
    if (!Overlay.IsValid() || Screen != EKWScreen::Playing || !IsValid(Catcher))
    {
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("KW Grab v2: starting capture by %s"), *Catcher->GetName());
    Grab = MakeShared<FKWGrabShot>();
    Super::GetPlayerViewPoint(Grab->Eye, Grab->InitialView);
    Screen = EKWScreen::Grabbing;
    Interaction->LeaveGameplay();
    FlushPressedKeys();
    SetPause(true);
    if (AHUD* GameHUD = GetHUD())
    {
        GameHUD->bShowHUD = false;
    }
    if (APawn* Victim = GetPawn())
    {
        Victim->SetActorHiddenInGame(true);
        Victim->DisableInput(this);
    }
    Overlay->Show(Screen);
    Grab->Start(*Catcher);
    // BP_GhostCharacter pauses the world on overlap. The core ticker continues in real time.
    GrabTicker = FTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &AKWPlayerController::TickGrab));
}

bool AKWPlayerController::TickGrab(float DeltaSeconds)
{
    if (!Grab || !Overlay.IsValid() || Screen != EKWScreen::Grabbing)
    {
        return false;
    }
    Grab->Time += FMath::Min(DeltaSeconds, 0.1f);
    if (Grab->Time >= DeathMenuTime)
    {
        GrabTicker.Reset();
        UE_LOG(LogTemp, Display, TEXT("KW Grab v2: showing death menu"));
        SetScreen(EKWScreen::Caught);
        return false;
    }
    Grab->Animate();
    return true;
}

float AKWPlayerController::GetGrabFade() const
{
    return Grab ? FMath::SmoothStep(1.48f, 1.94f, Grab->Time) : 1.f;
}

void AKWPlayerController::GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
    if (!Grab || Screen != EKWScreen::Grabbing)
    {
        Super::GetPlayerViewPoint(OutLocation, OutRotation);
        return;
    }
    const float T = Grab->Time;
    const float Turn = FMath::SmoothStep(0.f, 0.36f, T);
    const float Pull = FMath::SmoothStep(0.88f, 1.19f, T);
    const float Fall = FMath::SmoothStep(1.27f, 1.95f, T);
    const float Impact = FMath::SmoothStep(0.81f, 0.89f, T) * (1.f - FMath::SmoothStep(0.89f, 1.25f, T));
    OutLocation = Grab->Eye + Grab->Forward * (16.f * Pull) - FVector::UpVector * (38.f * Fall);
    const FRotator Aim = (Grab->Face - Grab->Eye).Rotation();
    OutRotation = FQuat::Slerp(Grab->InitialView.Quaternion(), Aim.Quaternion(), Turn).Rotator();
    OutRotation.Roll += 5.f * Impact * FMath::Sin(42.f * T) + 31.f * Fall;
    OutRotation.Pitch += 5.f * Pull - 34.f * Fall;
}
