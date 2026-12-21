#pragma once

#include "Camera/PlayerCameraManager.h"
#include "Engine/DeveloperSettings.h"
#include "KWHorrorCameraManager.generated.h"

/** First-person motion during normal gameplay. Set an amplitude to zero to disable it. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="First Person Camera Motion"))
class UKWCameraMotionSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    /** Smooth mouse and controller turns without delaying movement. */
    UPROPERTY(Config, EditAnywhere, Category="Looking Around")
    bool bSmoothLook = true;

    /** Higher values follow input more quickly. Lower values give a softer turn. */
    UPROPERTY(Config, EditAnywhere, Category="Looking Around", meta=(EditCondition="bSmoothLook", ClampMin="1", UIMax="60"))
    float LookRotationLagSpeed = 24.f;

    /** Maximum distance to either side of center, in centimeters. */
    UPROPERTY(Config, EditAnywhere, Category="Walking", meta=(ClampMin="0", UIMax="5", Units="cm"))
    float SwayDistance = 1.2f;

    /** Maximum camera tilt to either side, in degrees. */
    UPROPERTY(Config, EditAnywhere, Category="Walking", meta=(ClampMin="0", UIMax="2", Units="deg"))
    float SwayRoll = 0.3f;

    /** Full left-right cycles per second at normal walking speed. */
    UPROPERTY(Config, EditAnywhere, Category="Walking", meta=(ClampMin="0.01", UIMax="2.5"))
    float SwayCyclesPerSecond = 0.9f;

    /** Maximum rise and fall from eye height, in centimeters. */
    UPROPERTY(Config, EditAnywhere, Category="Idle Breathing", meta=(ClampMin="0", UIMax="2", Units="cm"))
    float BreathHeight = 0.35f;

    /** Maximum up/down tilt, in degrees. */
    UPROPERTY(Config, EditAnywhere, Category="Idle Breathing", meta=(ClampMin="0", UIMax="1", Units="deg"))
    float BreathPitch = 0.08f;

    UPROPERTY(Config, EditAnywhere, Category="Idle Breathing", meta=(ClampMin="1", UIMax="40"))
    float BreathsPerMinute = 14.f;

    /** Seconds to blend between standing still and walking. */
    UPROPERTY(Config, EditAnywhere, Category="Transitions", meta=(ClampMin="0.01", UIMax="1", Units="s"))
    float BlendDuration = 0.35f;
};

UCLASS()
class AKWHorrorCameraManager : public APlayerCameraManager
{
    GENERATED_BODY()

public:
    AKWHorrorCameraManager();
    virtual void UpdateCamera(float DeltaTime) override;

private:
    virtual void UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime) override;
    void ConfigureLookArm(ACharacter& Character);

    TWeakObjectPtr<class USpringArmComponent> LookArm;
    TWeakObjectPtr<APawn> StepPawn;

    UPROPERTY()
    class USoundBase* FootstepCue = nullptr;

    float WalkPhase = 0.f;
    float BreathPhase = 0.f;
    float WalkWeight = 0.f;
    float BreathWeight = 0.f;
    float StepCooldown = 0.f;
    bool bWasGroundedForSteps = true;
    bool bStepStateInitialized = false;

    FPostProcessSettings HorrorGrade;
    FPostProcessSettings OpeningTint;
    FPostProcessSettings BlackoutExposure;
    FPostProcessSettings GrabPostProcess;
};
