#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AKWPlayerController;
class SSlider;
class SVerticalBox;
enum class EKWScreen : uint8;

class SKWOverlay : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKWOverlay) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AKWPlayerController>, Owner)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    void Show(EKWScreen Screen);
    TSharedPtr<SWidget> GetPrimaryFocus() const;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry,
        const FSlateRect& Cull, FSlateWindowElementList& Elements, int32 Layer,
        const FWidgetStyle& Style, bool bEnabled) const override;
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
    TSharedRef<SWidget> BuildTitle(bool bSettings);
    TSharedRef<SWidget> BuildMenu(EKWScreen Screen);
    TSharedRef<SWidget> BuildPrompt();
    TSharedRef<SSlider> AddVolumeControl(SVerticalBox& Panel, int32 TextSize, float TopPadding);
    FReply OnPrimary();
    FReply OnRestart();
    FReply OnTitleSettings();
    FReply OnQuit();

    TWeakObjectPtr<AKWPlayerController> Owner;
    TSharedPtr<SWidget> Primary;
};
