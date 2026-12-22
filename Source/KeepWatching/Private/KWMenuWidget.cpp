#include "KWMenuWidget.h"
#include "KWAchievementWidget.h"
#include "KWPlayerController.h"
#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"

void UKWMenuWidget::NativeConstruct()
{
    Super::NativeConstruct();
    AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer());
    RestartButton->OnClicked.AddUniqueDynamic(this, &UKWMenuWidget::Restart);
    if (ResumeButton)
    {
        ResumeButton->OnClicked.AddUniqueDynamic(this, &UKWMenuWidget::Resume);
    }
    if (PreviewGrabButton)
    {
        bool bShowPreview = false;
#if WITH_EDITOR
        bShowPreview = Player && Player->CanPreviewGrab();
        PreviewGrabButton->OnClicked.AddUniqueDynamic(this, &UKWMenuWidget::PreviewGrab);
#endif
        PreviewGrabButton->SetVisibility(bShowPreview ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }

    if (Player)
    {
        const float Volume = Player->GetMasterVolume();
        MasterVolumeSlider->SetValue(Volume);
        VolumePercent->SetText(FText::AsPercent(Volume));
    }
    MasterVolumeSlider->OnValueChanged.AddUniqueDynamic(this, &UKWMenuWidget::ChangeVolume);
    MasterVolumeSlider->OnMouseCaptureEnd.AddUniqueDynamic(this, &UKWMenuWidget::SaveVolume);
    MasterVolumeSlider->OnControllerCaptureEnd.AddUniqueDynamic(this, &UKWMenuWidget::SaveVolume);
}

TSharedPtr<SWidget> UKWMenuWidget::GetPrimaryFocusWidget() const
{
    return (ResumeButton ? ResumeButton : RestartButton)->GetCachedWidget();
}

void UKWMenuWidget::ShowResults(const FKWAchievements& Results)
{
    if (Achievements)
    {
        Achievements->ShowResults(Results);
    }
}

void UKWMenuWidget::Resume()
{
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer()))
    {
        Player->PlayOrResume();
    }
}

void UKWMenuWidget::Restart()
{
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer()))
    {
        Player->RestartLevelFromMenu();
    }
}

void UKWMenuWidget::PreviewGrab()
{
#if WITH_EDITOR
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer()))
    {
        Player->PreviewGrabInEditor();
    }
#endif
}

void UKWMenuWidget::ChangeVolume(float Value)
{
    VolumePercent->SetText(FText::AsPercent(Value));
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer()))
    {
        Player->ChangeMasterVolume(Value);
    }
}

void UKWMenuWidget::SaveVolume()
{
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer()))
    {
        Player->SaveMasterVolume();
    }
}
