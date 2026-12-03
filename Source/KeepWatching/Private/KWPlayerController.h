#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "KWPlayerController.generated.h"

class ACharacter;
class SKWOverlay;
class UKWFuseInteraction;

enum class EKWScreen : uint8 { Title, Playing, Paused, Caught, Escaped, Restarting };

UCLASS()
class AKWPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    AKWPlayerController();

    void PlayOrResume();
    void RestartLevelFromMenu();
    UFUNCTION(BlueprintCallable, Category = "Objectives")
    void PlayerEscaped();
    void TogglePauseMenu();
    float GetMasterVolume() const;
    void ChangeMasterVolume(float Value);
    void SaveMasterVolume();
    EKWScreen GetScreen() const { return Screen; }
    const UKWFuseInteraction& GetInteraction() const { return *Interaction; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual void SetupInputComponent() override;

private:
    void TryInitialize();
    void SetScreen(EKWScreen NewScreen);
    void RegisterGhost(AActor* Actor);
    void BeginInteract();
    void EndInteract();

    UFUNCTION()
    void PlayerCaught();

    UPROPERTY()
    UKWFuseInteraction* Interaction;

    UPROPERTY()
    TSubclassOf<ACharacter> GhostClass;

    TSharedPtr<SKWOverlay> Overlay;
    FDelegateHandle SpawnHandle;
    EKWScreen Screen = EKWScreen::Title;
};
