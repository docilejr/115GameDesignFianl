#include "KWHorrorCameraManager.h"
#include "KWPlayerController.h"

AKWHorrorCameraManager::AKWHorrorCameraManager()
{
    HorrorGrade.bOverride_ColorSaturation = true;
    HorrorGrade.ColorSaturation = FVector4(1.f, 1.f, 1.f, 0.84f);
    HorrorGrade.bOverride_SceneColorTint = true;
    HorrorGrade.SceneColorTint = FLinearColor(0.94f, 0.98f, 1.f);
    HorrorGrade.bOverride_GrainIntensity = true;
    HorrorGrade.GrainIntensity = 0.12f;
}

void AKWHorrorCameraManager::UpdateCamera(float DeltaTime)
{
    Super::UpdateCamera(DeltaTime);
    const AKWPlayerController* Player = Cast<AKWPlayerController>(PCOwner);
    if (Player && Player->GetScreen() == EKWScreen::Playing && Player->GetPawn())
    {
        HorrorGrade.bOverride_VignetteIntensity = Player->GetEyeFatigue() > 0.f;
        HorrorGrade.VignetteIntensity = 0.4f + Player->GetEyeFatigue() * 0.6f;
        AddCachedPPBlend(HorrorGrade, 0.75f);
    }
}
