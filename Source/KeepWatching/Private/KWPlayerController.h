#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "KWEyeState.h"
#include "KWPlayerController.generated.h"

class ACharacter;
class SKWOverlay;
struct FKWGrabShot;
class UKWFuseInteraction;

enum class EKWScreen : uint8 { Title, Playing, Paused, Grabbing, Caught, Escaped, Restarting };

UCLASS()
class AKWPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    AKWPlayerController();

    virtual bool InputKey(FKey Key, EInputEvent EventType, float AmountDepressed, bool bGamepad) override;
    virtual void FlushPressedKeys() override;
    void PlayerCaught(ACharacter* Catcher);
    float GetGrabFade() const;
    virtual void GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;
    void PlayOrResume();
#if WITH_EDITOR
    bool CanPreviewGrab() const;
    void PreviewGrabInEditor();
    void PreviewBlinkInEditor();
#endif
    void RestartLevelFromMenu();
    UFUNCTION(BlueprintCallable, Category = "Objectives")
    void PlayerEscaped();
    void TogglePauseMenu();
    float GetMasterVolume() const;
    void ChangeMasterVolume(float Value);
    void SaveMasterVolume();
    float GetEyeClosure() const { return Blink.Closure; }
    float GetEyeFatigue() const { return Blink.Fatigue(); }
    bool AreEyesClosed() const { return Screen == EKWScreen::Playing && Blink.IsClosed(); }
    float GetGhostProximity() const { return GhostProximity; }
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
    void UpdateGhostProximity(float DeltaSeconds);
    void RegisterGhost(AActor* Actor);
    void BeginInteract();
    void EndInteract();

    bool TickGrab(float DeltaSeconds);
    TSharedPtr<FKWGrabShot> Grab;
    FDelegateHandle GrabTicker;

    UPROPERTY()
    UKWFuseInteraction* Interaction;

    UPROPERTY()
    TSubclassOf<ACharacter> GhostClass;

    TSharedPtr<SKWOverlay> Overlay;
    TArray<TWeakObjectPtr<AActor>> Ghosts;
    float PreviewCountdown = -1.f;
    FKWEyeState Blink;
    bool bBlinkHeld = false;
    bool bBlinkPressed = false;
    float GhostProximity = 0.f;
    FDelegateHandle SpawnHandle;
    EKWScreen Screen = EKWScreen::Title;
};
