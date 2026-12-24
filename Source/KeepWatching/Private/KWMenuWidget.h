#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KWMenuWidget.generated.h"

class UKWAchievementWidget;
class UBorder;
class UButton;
class UImage;
class USlider;
class UTextBlock;
class UWidget;
struct FKWAchievements;

/** Shared actions for the pause, caught and escape Widget Blueprints. */
UCLASS(Abstract, Blueprintable)
class UKWMenuWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    static constexpr float IntroDuration = 0.3f;
    static constexpr float IntroSlideOffset = 56.f;

    static FText FormatRunTime(float ElapsedSeconds);

    TSharedPtr<SWidget> GetPrimaryFocusWidget() const;
    FLinearColor GetBackdropColor() const;
    void ShowResults(const FKWAchievements& Results, float ElapsedSeconds = 0.f, bool bInFadeBackdrop = true);
    void AdvanceIntroAnimation(float DeltaSeconds);
    float GetIntroProgress() const { return IntroDuration > 0.f ? FMath::Clamp(IntroElapsed / IntroDuration, 0.f, 1.f) : 1.f; }

#if WITH_EDITOR
    UFUNCTION(BlueprintCallable, Category = "KeepWatching|Editor")
    static bool CreateOrUpdateResultBlueprints();

    UFUNCTION(BlueprintCallable, Category = "KeepWatching|Editor")
    static bool UpdatePauseAndGhostBlueprints();
#endif

protected:
    virtual void NativeConstruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
    UButton* RestartButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UButton* ResumeButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UButton* MainMenuButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UButton* PreviewGrabButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UImage* ResultImage = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UTextBlock* TimerText = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UKWAchievementWidget* Achievements = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UBorder* Backdrop = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UWidget* AnimatedContent = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    USlider* MasterVolumeSlider = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UTextBlock* VolumePercent = nullptr;

private:
    void ApplyIntroAnimation(float Alpha);

    UFUNCTION()
    void UpdateResultButtonLabels();

    UFUNCTION()
    void Resume();

    UFUNCTION()
    void Restart();

    UFUNCTION()
    void ReturnToMainMenu();

    UFUNCTION()
    void PreviewGrab();

    UFUNCTION()
    void ChangeVolume(float Value);

    UFUNCTION()
    void SaveVolume();

    float IntroElapsed = 0.f;
    bool bPlayingIntro = false;
    bool bFadeBackdrop = true;
};
