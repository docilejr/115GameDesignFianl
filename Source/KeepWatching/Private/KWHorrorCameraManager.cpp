#include "KWHorrorCameraManager.h"
#include "KWPlayerController.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

AKWHorrorCameraManager::AKWHorrorCameraManager()
{
    static ConstructorHelpers::FObjectFinder<USoundBase> PlayerFootsteps(
        TEXT("/Game/KeepWatchingArt/Audio/PlayerFootsteps_Cue.PlayerFootsteps_Cue"));
    FootstepCue = PlayerFootsteps.Object;

    HorrorGrade.bOverride_ColorSaturation = true;
    HorrorGrade.ColorSaturation = FVector4(1.f, 1.f, 1.f, 0.84f);
    HorrorGrade.bOverride_SceneColorTint = true;
    HorrorGrade.SceneColorTint = FLinearColor(0.94f, 0.98f, 1.f);
    HorrorGrade.bOverride_GrainIntensity = true;
    HorrorGrade.GrainIntensity = 0.12f;

    OpeningTint.bOverride_SceneColorTint = true;
    OpeningTint.SceneColorTint = FLinearColor(1.f, 0.93f, 0.68f);
    OpeningTint.bOverride_WhiteTemp = true;
    OpeningTint.WhiteTemp = 5000.f;
    OpeningTint.bOverride_ColorGain = true;
    OpeningTint.ColorGain = FVector4(1.04f, 0.99f, 0.80f, 1.f);

    // Fixed exposure keeps the unlit halls dark while the flashlight still lights surfaces.
    constexpr float BlackoutBrightness = 0.075f;
    BlackoutExposure.bOverride_AutoExposureMethod = true;
    BlackoutExposure.AutoExposureMethod = AEM_Histogram;
    BlackoutExposure.bOverride_AutoExposureMinBrightness = true;
    BlackoutExposure.AutoExposureMinBrightness = BlackoutBrightness;
    BlackoutExposure.bOverride_AutoExposureMaxBrightness = true;
    BlackoutExposure.AutoExposureMaxBrightness = BlackoutBrightness;
    BlackoutExposure.bOverride_AutoExposureBias = true;
    BlackoutExposure.AutoExposureBias = -0.5f;

    GrabPostProcess.bOverride_MotionBlurAmount = true;
    GrabPostProcess.MotionBlurAmount = 0.f;
    GrabPostProcess.bOverride_MotionBlurMax = true;
    GrabPostProcess.MotionBlurMax = 0.f;
    GrabPostProcess.bOverride_MotionBlurPerObjectSize = true;
    GrabPostProcess.MotionBlurPerObjectSize = 0.f;
}

void AKWHorrorCameraManager::ConfigureLookArm(ACharacter& Character)
{
    USpringArmComponent* Arm = LookArm.Get();
    if (!Arm || Arm->GetOwner() != &Character)
    {
        UCameraComponent* Eye = Character.FindComponentByClass<UCameraComponent>();
        if (!Eye || !Eye->GetAttachParent())
        {
            return;
        }

        Arm = Cast<USpringArmComponent>(Eye->GetAttachParent());
        if (!Arm)
        {
            // Keep the original eye pivot and let the spring arm alone follow control rotation.
            Arm = NewObject<USpringArmComponent>(&Character);
            Arm->SetupAttachment(Eye->GetAttachParent(), Eye->GetAttachSocketName());
            Arm->SetRelativeLocation(Eye->GetRelativeLocation());
            Arm->TargetArmLength = 0.f;
            Arm->bDoCollisionTest = false;
            Arm->bUsePawnControlRotation = true;
            Arm->bEnableCameraLag = false;
            Arm->bUseCameraLagSubstepping = true;
            Arm->CameraLagMaxTimeStep = 1.f / 120.f;
            Arm->RegisterComponent();
            Eye->bUsePawnControlRotation = false;
            Eye->AttachToComponent(Arm, FAttachmentTransformRules::SnapToTargetNotIncludingScale,
                USpringArmComponent::SocketName);
        }
        LookArm = Arm;
    }

    const UKWCameraMotionSettings& Settings = *GetDefault<UKWCameraMotionSettings>();
    Arm->bEnableCameraRotationLag = Settings.bSmoothLook;
    Arm->CameraRotationLagSpeed = Settings.LookRotationLagSpeed;
}

void AKWHorrorCameraManager::UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime)
{
    const AKWPlayerController* Player = Cast<AKWPlayerController>(PCOwner);
    ACharacter* Character = Cast<ACharacter>(OutVT.Target);
    if (Player && Character && Character == Player->GetPawn())
    {
        ConfigureLookArm(*Character);
    }
    Super::UpdateViewTargetInternal(OutVT, DeltaTime);

    if (!Player || !Character || Character != Player->GetPawn() || Player->GetScreen() != EKWScreen::Playing)
    {
        bStepStateInitialized = false;
        return;
    }

    if (StepPawn.Get() != Character)
    {
        StepPawn = Character;
        bStepStateInitialized = false;
    }

    const UKWCameraMotionSettings& Settings = *GetDefault<UKWCameraMotionSettings>();
    const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
    const bool bGrounded = Movement->IsMovingOnGround();
    const float Speed = Character->GetVelocity().Size2D();
    const float SpeedRatio = FMath::Clamp(Speed / FMath::Max(Movement->GetMaxSpeed(), 1.f), 0.f, 1.f);
    const float Stride = FMath::SmoothStep(0.f, 1.f, SpeedRatio);
    const float BlendRate = 1.f / FMath::Max(Settings.BlendDuration, 0.01f);
    WalkWeight = FMath::FInterpConstantTo(WalkWeight, bGrounded ? Stride : 0.f, DeltaTime, BlendRate);
    BreathWeight = FMath::FInterpConstantTo(BreathWeight, bGrounded ? 1.f - Stride : 0.f, DeltaTime, BlendRate);

    const float Cycle = 2.f * PI;
    const float Cadence = Settings.SwayCyclesPerSecond * FMath::Lerp(0.55f, 1.f, SpeedRatio);
    const float PrevWalkPhase = WalkPhase;
    WalkPhase = FMath::Fmod(WalkPhase + Cycle * Cadence * DeltaTime, Cycle);
    BreathPhase = FMath::Fmod(BreathPhase + Cycle * Settings.BreathsPerMinute / 60.f * DeltaTime, Cycle);

    auto CrossedPhase = [PrevWalkPhase, NewPhase = WalkPhase](float Target)
    {
        if (PrevWalkPhase <= NewPhase)
        {
            return PrevWalkPhase < Target && NewPhase >= Target;
        }
        return PrevWalkPhase < Target || NewPhase >= Target;
    };

    StepCooldown = FMath::Max(0.f, StepCooldown - DeltaTime);
    const bool bJustLanded = bStepStateInitialized && !bWasGroundedForSteps && bGrounded;
    const bool bMoving = bGrounded && Speed >= 30.f;
    const bool bStepped = bStepStateInitialized && bMoving &&
        (CrossedPhase(0.5f * PI) || CrossedPhase(1.5f * PI));
    if (FootstepCue && StepCooldown <= 0.f && (bStepped || bJustLanded))
    {
        const float StepVolume = bJustLanded ? 1.f : FMath::Lerp(0.45f, 1.f, SpeedRatio);
        UGameplayStatics::PlaySound2D(this, FootstepCue, StepVolume, 1.f);
        StepCooldown = 0.18f;
    }
    bWasGroundedForSteps = bGrounded;
    bStepStateInitialized = true;

    // Offset the freshly calculated pawn view before Unreal blends to other cameras.
    FMinimalViewInfo& View = OutVT.POV;
    // Spring arm quaternion interpolation can bank the horizon on diagonal turns.
    if (Settings.bSmoothLook && LookArm.IsValid())
    {
        View.Rotation.Roll = Character->GetViewRotation().Roll;
    }
    const float Sway = WalkWeight * FMath::Sin(WalkPhase);
    const float Breath = BreathWeight * FMath::Sin(BreathPhase);
    View.Location += FRotationMatrix(View.Rotation).GetUnitAxis(EAxis::Y) * (Settings.SwayDistance * Sway);
    View.Rotation.Roll += Settings.SwayRoll * Sway;
    View.Location.Z += Settings.BreathHeight * Breath;
    View.Rotation.Pitch += Settings.BreathPitch * Breath;
}

void AKWHorrorCameraManager::UpdateCamera(float DeltaTime)
{
    const AKWPlayerController* Player = Cast<AKWPlayerController>(PCOwner);
    FMinimalViewInfo ShotView;
    const bool bOpening = Player && Player->GetOpeningCamera(ShotView);
    const bool bGrab = !bOpening && Player && Player->GetGrabCamera(ShotView);
    if (bOpening || bGrab)
    {
        // Apply after level volumes and prevent the inherited camera settings from restoring blur.
        ClearCachedPPBlends();
        AddCachedPPBlend(HorrorGrade, 0.75f);
        if (bOpening)
        {
            AddCachedPPBlend(OpeningTint, 1.f);
        }
        AddCachedPPBlend(GrabPostProcess, 1.f);
        ShotView.PostProcessSettings.bOverride_MotionBlurAmount = true;
        ShotView.PostProcessSettings.MotionBlurAmount = 0.f;
        ShotView.PostProcessSettings.bOverride_MotionBlurMax = true;
        ShotView.PostProcessSettings.MotionBlurMax = 0.f;
        ShotView.PostProcessSettings.bOverride_MotionBlurPerObjectSize = true;
        ShotView.PostProcessSettings.MotionBlurPerObjectSize = 0.f;
        ShotView.PostProcessBlendWeight = 1.f;
        FillCameraCache(ShotView);
        return;
    }

    Super::UpdateCamera(DeltaTime);
    if (Player && Player->GetScreen() == EKWScreen::Playing && Player->GetPawn())
    {
        AddCachedPPBlend(HorrorGrade, 0.75f);
        if (Player->IsLightingBlackout())
        {
            AddCachedPPBlend(BlackoutExposure, 1.f);
        }
    }
}
