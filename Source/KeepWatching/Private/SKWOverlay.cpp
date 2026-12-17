#include "SKWOverlay.h"
#include "KWFuseInteraction.h"
#include "KWPlayerController.h"
#include "Fonts/CompositeFont.h"
#include "Rendering/DrawElements.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KeepWatchingUI"

namespace
{
    const FLinearColor Ink(0.025f, 0.036f, 0.039f);
    const FLinearColor Paper(0.90f, 0.90f, 0.81f);
    const FLinearColor Muted(0.62f, 0.68f, 0.64f);
    const FLinearColor Amber(0.88f, 0.54f, 0.22f);

    FSlateFontInfo UIFont(int32 Size)
    {
        static const TSharedRef<FCompositeFont> Face = MakeShared<FCompositeFont>(
            FName(TEXT("Regular")), FPaths::ProjectContentDir() / TEXT("Slate/Fonts/KeepWatchingUI.otf"),
            EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
        return FSlateFontInfo(Face, Size, TEXT("Regular"));
    }

    TSharedRef<STextBlock> Label(const FText& Text, int32 Size, FLinearColor Color)
    {
        return SNew(STextBlock).Text(Text).Font(UIFont(Size)).ColorAndOpacity(Color);
    }

    const FSlateBrush* WhiteBrush()
    {
        return FCoreStyle::Get().GetBrush("WhiteBrush");
    }
}

void SKWOverlay::Construct(const FArguments& Args)
{
    Owner = Args._Owner;
    ForceVolatile(true);
}

void SKWOverlay::Show(EKWScreen Screen)
{
    Primary.Reset();
    if (Screen == EKWScreen::Grabbing)
    {
        SetVisibility(EVisibility::HitTestInvisible);
        ChildSlot[SNew(SBox)];
        return;
    }
    const bool bPlaying = Screen == EKWScreen::Playing;
    SetVisibility(bPlaying ? EVisibility::HitTestInvisible : EVisibility::Visible);
    ChildSlot[bPlaying ? BuildPrompt() : BuildMenu(Screen)];
}

int32 SKWOverlay::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& Cull, FSlateWindowElementList& Elements, int32 Layer,
    const FWidgetStyle& Style, bool bEnabled) const
{
    if (Owner.IsValid() && (Owner->GetScreen() == EKWScreen::Grabbing || Owner->GetScreen() == EKWScreen::Caught))
    {
        const float Fade = Owner->GetGrabFade();
        FSlateDrawElement::MakeBox(Elements, Layer++, Geometry.ToPaintGeometry(), WhiteBrush(),
            ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, Fade));
    }
    if (Owner.IsValid() && Owner->GetScreen() == EKWScreen::Playing)
    {
        const float Strength = Owner->GetGhostProximity();
        if (Strength > 0.f)
        {
            const FLinearColor Edge(0.46f, 0.008f, 0.012f, 0.72f * Strength);
            const FLinearColor Clear(Edge.R, Edge.G, Edge.B, 0.f);
            const auto DrawEdges = [&](FVector2D Axis, EOrientation Orientation)
            {
                TArray<FSlateGradientStop> Stops;
                Stops.Reserve(4);
                Stops.Emplace(FVector2D::ZeroVector, Edge);
                Stops.Emplace(Axis * 0.17f, Clear);
                Stops.Emplace(Axis * 0.83f, Clear);
                Stops.Emplace(Axis, Edge);
                FSlateDrawElement::MakeGradient(Elements, Layer, Geometry.ToPaintGeometry(),
                    Stops, Orientation, ESlateDrawEffect::None);
            };
            const FVector2D Size = Geometry.GetLocalSize();
            DrawEdges(FVector2D(Size.X, 0.f), Orient_Vertical);
            DrawEdges(FVector2D(0.f, Size.Y), Orient_Horizontal);
            ++Layer;
        }
    }
    const int32 LastLayer = SCompoundWidget::OnPaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
    if (!Owner.IsValid() || Owner->GetScreen() != EKWScreen::Playing)
    {
        return LastLayer;
    }
    // Let the lids droop as focus deteriorates, including on low blur quality.
    const float Closure = FMath::Max(Owner->GetEyeClosure(), 0.25f * Owner->GetEyeFatigue());
    if (Closure <= 0.f)
    {
        return LastLayer;
    }
    // Draw above both the red vignette and the interaction prompts.
    const FVector2D Size = Geometry.GetLocalSize();
    const float Half = Size.Y * 0.5f;
    const float Gap = Half * (1.f - FMath::SmoothStep(0.f, 1.f, Closure));
    if (Gap < 1.f)
    {
        FSlateDrawElement::MakeBox(Elements, LastLayer + 1, Geometry.ToPaintGeometry(),
            WhiteBrush(), ESlateDrawEffect::None, FLinearColor::Black);
    }
    else
    {
        const float Feather = FMath::Min(Size.Y * 0.045f, Gap);
        const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);
        TArray<FSlateGradientStop> Lids;
        Lids.Emplace(FVector2D(0.f, 0.f), FLinearColor::Black);
        Lids.Emplace(FVector2D(0.f, Half - Gap), FLinearColor::Black);
        Lids.Emplace(FVector2D(0.f, Half - Gap + Feather), Clear);
        Lids.Emplace(FVector2D(0.f, Half + Gap - Feather), Clear);
        Lids.Emplace(FVector2D(0.f, Half + Gap), FLinearColor::Black);
        Lids.Emplace(FVector2D(0.f, Size.Y), FLinearColor::Black);
        FSlateDrawElement::MakeGradient(Elements, LastLayer + 1, Geometry.ToPaintGeometry(),
            Lids, Orient_Horizontal, ESlateDrawEffect::None);
    }
    return LastLayer + 1;
}

TSharedPtr<SWidget> SKWOverlay::GetPrimaryFocus() const
{
    return Primary;
}

FReply SKWOverlay::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    // Clicking the backdrop keeps keyboard focus inside the paused menu.
    return Primary.IsValid() ? FReply::Handled().SetUserFocus(Primary.ToSharedRef(), EFocusCause::Mouse)
                             : SCompoundWidget::OnMouseButtonDown(Geometry, Event);
}

FReply SKWOverlay::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Owner.IsValid() && Owner->GetScreen() == EKWScreen::Paused &&
        (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::P))
    {
        if (!Event.IsRepeat())
        {
            Owner->TogglePauseMenu();
        }
        return FReply::Handled();
    }
    return SCompoundWidget::OnPreviewKeyDown(Geometry, Event);
}

FReply SKWOverlay::OnPrimary()
{
    if (Owner.IsValid())
    {
        if (Owner->GetScreen() == EKWScreen::Caught || Owner->GetScreen() == EKWScreen::Escaped)
        {
            Owner->RestartLevelFromMenu();
        }
        else
        {
            Owner->PlayOrResume();
        }
    }
    return FReply::Handled();
}

FReply SKWOverlay::OnRestart()
{
    if (Owner.IsValid())
    {
        Owner->RestartLevelFromMenu();
    }
    return FReply::Handled();
}

TSharedRef<SWidget> SKWOverlay::BuildMenu(EKWScreen Screen)
{
    const bool bTitle = Screen == EKWScreen::Title;
    const bool bCaught = Screen == EKWScreen::Caught;
    const bool bEscaped = Screen == EKWScreen::Escaped;
    const FText Restart = LOCTEXT("Restart", "重新開始");
    const FText Heading = bTitle ? LOCTEXT("School", "校舍") :
        bCaught ? LOCTEXT("Caught", "你被抓住了") :
        bEscaped ? LOCTEXT("Escaped", "逃離成功") : LOCTEXT("Pause", "遊戲暫停");
    const FText Action = bTitle ? LOCTEXT("Start", "開始遊戲") :
        ((bCaught || bEscaped) ? Restart : LOCTEXT("Resume", "繼續遊戲"));

    TSharedRef<SVerticalBox> Panel = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            Label(Heading, 16, Amber)
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 22)
        [
            SNew(STextBlock).Text(FText::FromString(bCaught ? TEXT("YOU DIED") : TEXT("KEEP WATCHING")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 34)).ColorAndOpacity(Paper)
        ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SAssignNew(Primary, SButton)
            .ButtonColorAndOpacity(Amber).ContentPadding(FMargin(18, 8))
            .HAlign(HAlign_Center).OnClicked(this, &SKWOverlay::OnPrimary)
            [Label(Action, 17, Ink)]
        ];

#if WITH_EDITOR
    if (Owner.IsValid() && Owner->CanPreviewGrab())
    {
        Panel->AddSlot().AutoHeight().Padding(0, 7, 0, 0)
        [
            SNew(SButton).ContentPadding(FMargin(18, 7)).HAlign(HAlign_Center)
            .ButtonColorAndOpacity(FLinearColor(0.09f, 0.23f, 0.26f))
            .OnClicked_Lambda([this]()
            {
                if (Owner.IsValid())
                {
                    Owner->PreviewBlinkInEditor();
                }
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Text(LOCTEXT("PreviewBlink", "TEST BLINK  /  Q"))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(Paper)
            ]
        ];
        Panel->AddSlot().AutoHeight().Padding(0, 7, 0, 0)
        [
            SNew(SButton).ContentPadding(FMargin(18, 7)).HAlign(HAlign_Center)
            .ButtonColorAndOpacity(FLinearColor(0.42f, 0.045f, 0.035f))
            .OnClicked_Lambda([this]()
            {
                if (Owner.IsValid())
                {
                    Owner->PreviewGrabInEditor();
                }
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Text(LOCTEXT("PreviewGrab", "PREVIEW GRAB"))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(Paper)
            ]
        ];
    }
#endif

    if (Screen == EKWScreen::Paused)
    {
        Panel->AddSlot().AutoHeight().Padding(0, 7, 0, 0)
        [
            SNew(SButton).ContentPadding(FMargin(18, 6)).HAlign(HAlign_Center)
            .ButtonColorAndOpacity(FLinearColor(0.19f, 0.23f, 0.23f))
            .OnClicked(this, &SKWOverlay::OnRestart)[Label(Restart, 15, Paper)]
        ];
    }

    Panel->AddSlot().AutoHeight().Padding(0, 22, 0, 3)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1)[Label(LOCTEXT("Volume", "主音量"), 13, Paper)]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(STextBlock).Font(UIFont(13)).ColorAndOpacity(Muted)
            .Text_Lambda([this] { return FText::AsPercent(Owner.IsValid() ? Owner->GetMasterVolume() : 0.f); })
        ]
    ];
    Panel->AddSlot().AutoHeight()
    [
        SNew(SBox).HeightOverride(24)
        [
            SNew(SSlider).StepSize(0.05f).SliderHandleColor(Amber).SliderBarColor(Muted)
            .Value_Lambda([this] { return Owner.IsValid() ? Owner->GetMasterVolume() : 0.f; })
            .OnValueChanged_Lambda([this](float V) { if (Owner.IsValid()) Owner->ChangeMasterVolume(V); })
            .OnMouseCaptureEnd_Lambda([this] { if (Owner.IsValid()) Owner->SaveMasterVolume(); })
            .OnControllerCaptureEnd_Lambda([this] { if (Owner.IsValid()) Owner->SaveMasterVolume(); })
        ]
    ];
    Panel->AddSlot().AutoHeight().Padding(0, 14, 0, 0)
    [
        Label(LOCTEXT("Controls", "WASD 移動   ·   Q BLINK   ·   E 互動   ·   P 暫停"), 12, Muted)
    ];

    // Fit the whole card into a small PIE window while keeping its normal size at 1080p.
    return SNew(SBorder).BorderImage(WhiteBrush())
        .BorderBackgroundColor(FLinearColor(0.003f, 0.009f, 0.011f, 0.66f))
        .Padding(FMargin(22, 12)).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [
                SNew(SBox).WidthOverride(410)
                [
                    SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Ink)
                    .Padding(FMargin(32, 25))[Panel]
                ]
            ]
        ];
}

TSharedRef<SWidget> SKWOverlay::BuildPrompt()
{
    return SNew(SOverlay)
        + SOverlay::Slot()
        [
            SNew(SBackgroundBlur).Padding(FMargin(0.f))
            .BlurStrength_Lambda([this]()
            {
                return Owner.IsValid() ? 14.f * Owner->GetEyeFatigue() : 0.f;
            })
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(8, 0, 8, 50)
        [
            SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(FLinearColor(0.015f, 0.02f, 0.02f, 0.92f))
            .Padding(FMargin(14, 8))
            .Visibility_Lambda([this]
            {
                return Owner.IsValid() && (Owner->GetInteraction().HasPrompt() || Owner->GetInteraction().HasFeedback())
                    ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
            })
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 9, 0)
                    [
                        SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Amber)
                        .Visibility_Lambda([this] { return Owner.IsValid() && Owner->GetInteraction().HasPrompt()
                            ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
                        .Padding(FMargin(7, 1))[Label(FText::FromString(TEXT("E")), 14, Ink)]
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [
                        SNew(STextBlock).Font(UIFont(15)).ColorAndOpacity(Paper)
                        .Text_Lambda([this]
                        {
                            if (!Owner.IsValid())
                            {
                                return FText::GetEmpty();
                            }
                            const UKWFuseInteraction& Repair = Owner->GetInteraction();
                            if (Repair.HasPrompt())
                            {
                                return LOCTEXT("Hold", "長按修復配電箱");
                            }
                            if (Repair.HasRestoredPower())
                            {
                                return LOCTEXT("PowerRestored", "電力已恢復，返回大廳出口");
                            }
                            return FText::Format(LOCTEXT("RepairedCount", "配電箱已修復 {0}/{1}"),
                                FText::AsNumber(Repair.GetRepairedCount()), FText::AsNumber(Repair.RequiredBoxes));
                        })
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SBox).HeightOverride(5)
                    .Visibility_Lambda([this] { return Owner.IsValid() && Owner->GetInteraction().GetProgress() > 0.f
                        ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
                    [
                        SNew(SProgressBar).FillColorAndOpacity(Amber)
                        .Percent_Lambda([this]() -> TOptional<float>
                        { return Owner.IsValid() ? Owner->GetInteraction().GetProgress() : 0.f; })
                    ]
                ]
            ]
        ];
}

#undef LOCTEXT_NAMESPACE
