#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "KWAchievements.h"
#include "KWPlayerController.generated.h"

class ACharacter;
class SKWOverlay;
class UAnimSequence;
class UFont;
class USoundBase;
class USoundCue;
struct FMinimalViewInfo;
struct FKWGrabShot;
struct FKWOpeningShot;
class UKWMenuWidget;
class UKWFlashlightWidget;
class UKWFuseInteraction;
class UKWGhostSight;
class UKWLightingOutage;
class UKWTitleWidget;

enum class EKWScreen : uint8 { Title, TitleSettings, Opening, Playing, Paused, Grabbing, Caught, Escaped, Restarting };

UCLASS()
class AKWPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    AKWPlayerController();

    void PlayerCaught(ACharacter* Catcher);
    float GetGrabBlurStrength() const;
    float GetGrabFade() const;
    bool GetGrabCamera(FMinimalViewInfo& View) const;
    bool GetOpeningCamera(FMinimalViewInfo& View) const;
    virtual void GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;
    virtual void SetPawn(APawn* InPawn) override;
    void PlayOrResume();
    void ToggleTitleSettings();
    void QuitFromTitle();
#if WITH_EDITOR
    bool CanPreviewGrab() const;
    void PreviewGrabInEditor();
#endif
    void RestartLevelFromMenu();
    void ReturnToTitleFromMenu();
    UFUNCTION(BlueprintCallable, Category = "Objectives")
    void PlayerEscaped();
    void TogglePauseMenu();
    float GetMasterVolume() const;
    void ChangeMasterVolume(float Value);
    void SaveMasterVolume();
    float GetGhostProximity() const { return GhostProximity; }
    EKWScreen GetScreen() const { return Screen; }
    bool IsLightingBlackout() const;
    bool CanStare() const;
    UFUNCTION(BlueprintPure, Category = "Lighting")
    UKWLightingOutage* GetLightingManager() const { return LightingManager; }
    const UKWFuseInteraction& GetInteraction() const { return *Interaction; }
    UKWTitleWidget* GetOrCreateTitleWidget();
    const UFont* GetTitleSettingsFont() const { return TitleSettingsFont; }
    UKWFlashlightWidget* GetOrCreateFlashlightWidget();
    UKWMenuWidget* CreateMenuWidget();

protected:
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

    void PrepareOpening();
    void StartOpening();
    void FinishOpening();
    bool TickOpening(float DeltaSeconds);
    TSharedPtr<FKWOpeningShot> Opening;
    FDelegateHandle OpeningTicker;

    bool TickGrab(float DeltaSeconds);
    TSharedPtr<FKWGrabShot> Grab;
    FDelegateHandle GrabTicker;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction", meta = (AllowPrivateAccess = "true"))
    UKWFuseInteraction* Interaction;

    UPROPERTY(EditDefaultsOnly, Category = "Lighting")
    TSoftClassPtr<UKWLightingOutage> LightingManagerClass;

    UPROPERTY(Transient)
    UKWLightingOutage* LightingManager = nullptr;

    UPROPERTY()
    TSubclassOf<ACharacter> GhostClass;

    UPROPERTY()
    TSoftClassPtr<UKWGhostSight> GhostSightClass;

    UPROPERTY()
    UAnimSequence* GhostCatchSequence;

    UPROPERTY()
    USoundCue* GhostCatchCue;

    UPROPERTY()
    USoundBase* OpeningWakeSound = nullptr;

    UPROPERTY(EditDefaultsOnly, Category = "UI")
    TSoftClassPtr<UKWTitleWidget> TitleWidgetClass;

    UPROPERTY(EditDefaultsOnly, Category = "UI")
    UFont* TitleSettingsFont = nullptr;

    UPROPERTY(Transient)
    UKWTitleWidget* TitleWidget = nullptr;

    UPROPERTY(EditDefaultsOnly, Category = "UI")
    TSoftClassPtr<UKWFlashlightWidget> FlashlightWidgetClass;

    UPROPERTY(Transient)
    UKWFlashlightWidget* FlashlightWidget = nullptr;

    UPROPERTY(EditDefaultsOnly, Category = "UI")
    TSoftClassPtr<UKWMenuWidget> PauseWidgetClass;

    UPROPERTY(EditDefaultsOnly, Category = "UI")
    TSoftClassPtr<UKWMenuWidget> CaughtWidgetClass;

    UPROPERTY(Transient)
    UKWMenuWidget* PendingCaughtMenu = nullptr;

    UPROPERTY(EditDefaultsOnly, Category = "UI")
    TSoftClassPtr<UKWMenuWidget> EscapeWidgetClass;

    FKWRun Run;
    TWeakObjectPtr<UBoolProperty> EyesClosed;
    TWeakObjectPtr<UBoolProperty> ForcedBlink;

    TSharedPtr<SKWOverlay> Overlay;
    TArray<TWeakObjectPtr<AActor>> Ghosts;
    float PreviewCountdown = -1.f;
    float GhostProximity = 0.f;
    FDelegateHandle SpawnHandle;
    EKWScreen Screen = EKWScreen::Title;
};
