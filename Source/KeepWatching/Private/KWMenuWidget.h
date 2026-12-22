#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KWMenuWidget.generated.h"

class UKWAchievementWidget;
class UButton;
class USlider;
class UTextBlock;
struct FKWAchievements;

/** Shared actions for the pause, caught and escape Widget Blueprints. */
UCLASS(Abstract, Blueprintable)
class UKWMenuWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    TSharedPtr<SWidget> GetPrimaryFocusWidget() const;
    void ShowResults(const FKWAchievements& Results);

protected:
    virtual void NativeConstruct() override;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
    UButton* RestartButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UButton* ResumeButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UButton* PreviewGrabButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UKWAchievementWidget* Achievements = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
    USlider* MasterVolumeSlider = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
    UTextBlock* VolumePercent = nullptr;

private:
    UFUNCTION()
    void Resume();

    UFUNCTION()
    void Restart();

    UFUNCTION()
    void PreviewGrab();

    UFUNCTION()
    void ChangeVolume(float Value);

    UFUNCTION()
    void SaveVolume();
};
