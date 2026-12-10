#pragma once

#include "Camera/PlayerCameraManager.h"
#include "KWHorrorCameraManager.generated.h"

UCLASS()
class AKWHorrorCameraManager : public APlayerCameraManager
{
    GENERATED_BODY()

public:
    AKWHorrorCameraManager();
    virtual void UpdateCamera(float DeltaTime) override;

private:
    FPostProcessSettings HorrorGrade;
};
