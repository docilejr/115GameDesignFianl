#include "SKWOverlay.h"
#include "KWMenuWidget.h"
#include "KWFlashlightWidget.h"
#include "KWFuseInteraction.h"
#include "KWPlayerController.h"
#include "KWTitleWidget.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/Font.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Rendering/DrawElements.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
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

    TSharedRef<STextBlock> Label(const FText& Text, const FSlateFontInfo& Font, FLinearColor Color)
    {
        return SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color);
    }

    TSharedRef<STextBlock> Label(const FText& Text, int32 Size, FLinearColor Color)
    {
        return Label(Text, UIFont(Size), Color);
    }

    const FSlateBrush* WhiteBrush()
    {
        return FCoreStyle::Get().GetBrush("WhiteBrush");
    }

    const FButtonStyle& TitleButtonStyle()
    {
        static const FButtonStyle Style = FButtonStyle()
            .SetNormal(FSlateColorBrush(FLinearColor(0.028f, 0.038f, 0.042f, 0.86f)))
            .SetHovered(FSlateColorBrush(FLinearColor(0.23f, 0.129f, 0.061f)))
            .SetPressed(FSlateColorBrush(FLinearColor(0.13f, 0.074f, 0.036f)))
            .SetNormalPadding(FMargin(0.f))
            .SetPressedPadding(FMargin(0.f));
        return Style;
    }

    TSharedRef<SButton> TitleButton(const FText& Text, const FOnClicked& OnClicked,
        FLinearColor Color = Paper, const FSlateFontInfo& Font = UIFont(28))
    {
        return SNew(SButton).ButtonStyle(&TitleButtonStyle()).ContentPadding(FMargin(19, 7))
            .HAlign(HAlign_Left).OnClicked(OnClicked)[Label(Text, Font, Color)];
    }
}

void SKWOverlay::Construct(const FArguments& Args)
{
    Owner = Args._Owner;
}

void SKWOverlay::Show(EKWScreen Screen)
{
    Primary.Reset();
    SetRenderOpacity(1.f);
    if (Screen == EKWScreen::Opening)
    {
        // Keep the title visible while the cutscene fades the overlay out.
        SetVisibility(EVisibility::HitTestInvisible);
        return;
    }
    if (Screen == EKWScreen::Grabbing || Screen == EKWScreen::Caught)
    {
        const bool bGrabbing = Screen == EKWScreen::Grabbing;
        SetVisibility(bGrabbing ? EVisibility::HitTestInvisible : EVisibility::Visible);
        TSharedRef<SWidget> Content = SNullWidget::NullWidget;
        if (bGrabbing)
        {
            const UKWMenuWidget* Menu = Owner.IsValid() ? Owner->CreateMenuWidget() : nullptr;
            const FLinearColor BackdropColor = Menu ? Menu->GetBackdropColor() : FLinearColor::Transparent;
            Content =
                SNew(SImage).Image(WhiteBrush())
                .ColorAndOpacity_Lambda([this, BackdropColor]
                {
                    const float Fade = Owner.IsValid() ? Owner->GetGrabFade() : 1.f;
                    FLinearColor Color = BackdropColor;
                    Color.A *= Fade;
                    return FSlateColor(Color);
                });
        }
        else
        {
            Content = BuildMenu();
        }

        ChildSlot
        [
            SNew(SBackgroundBlur).Padding(0.f).ForceVolatile(true)
            .BlurStrength_Lambda([this] { return Owner.IsValid() ? Owner->GetGrabBlurStrength() : 0.f; })
            [
                Content
            ]
        ];
        return;
    }
    if (Screen == EKWScreen::Title || Screen == EKWScreen::TitleSettings)
    {
        SetVisibility(EVisibility::Visible);
        ChildSlot[BuildTitle(Screen == EKWScreen::TitleSettings)];
    }
    else
    {
        const bool bPlaying = Screen == EKWScreen::Playing;
        SetVisibility(bPlaying ? EVisibility::HitTestInvisible : EVisibility::Visible);
        ChildSlot[bPlaying ? BuildPrompt() : BuildMenu()];
    }
}

int32 SKWOverlay::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& Cull, FSlateWindowElementList& Elements, int32 Layer,
    const FWidgetStyle& Style, bool bEnabled) const
{
    if (Owner.IsValid() && (Owner->GetScreen() == EKWScreen::Title ||
        Owner->GetScreen() == EKWScreen::TitleSettings || Owner->GetScreen() == EKWScreen::Opening))
    {
        const float Opacity = Style.GetColorAndOpacityTint().A;
        if (Opacity <= 0.f)
        {
            return Layer;
        }

        const float Width = Geometry.GetLocalSize().X;
        TArray<FSlateGradientStop> Stops;
        Stops.Emplace(FVector2D::ZeroVector, FLinearColor(0.f, 0.f, 0.f, 0.76f * Opacity));
        Stops.Emplace(FVector2D(Width * 0.28f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.34f * Opacity));
        Stops.Emplace(FVector2D(Width * 0.58f, 0.f), FLinearColor::Transparent);
        Stops.Emplace(FVector2D(Width, 0.f), FLinearColor::Transparent);
        FSlateDrawElement::MakeGradient(Elements, Layer++, Geometry.ToPaintGeometry(),
            Stops, Orient_Vertical, ESlateDrawEffect::None);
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
    return SCompoundWidget::OnPaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
}

TSharedPtr<SWidget> SKWOverlay::GetPrimaryFocus() const
{
    return Primary;
}

FReply SKWOverlay::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    // Clicking the backdrop keeps keyboard focus inside the menu.
    return Primary.IsValid() ? FReply::Handled().SetUserFocus(Primary.ToSharedRef(), EFocusCause::Mouse)
                             : SCompoundWidget::OnMouseButtonDown(Geometry, Event);
}

FReply SKWOverlay::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Owner.IsValid() && Owner->GetScreen() == EKWScreen::TitleSettings && Event.GetKey() == EKeys::Escape)
    {
        return Event.IsRepeat() ? FReply::Handled() : OnTitleSettings();
    }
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
        Owner->PlayOrResume();
    }
    return FReply::Handled();
}

FReply SKWOverlay::OnTitleSettings()
{
    if (Owner.IsValid())
    {
        Owner->ToggleTitleSettings();
    }
    return FReply::Handled();
}

FReply SKWOverlay::OnQuit()
{
    if (Owner.IsValid())
    {
        Owner->QuitFromTitle();
    }
    return FReply::Handled();
}

TSharedRef<SWidget> SKWOverlay::BuildTitle(bool bSettings)
{
    if (!bSettings && Owner.IsValid())
    {
        if (UKWTitleWidget* TitleWidget = Owner->GetOrCreateTitleWidget())
        {
            TSharedRef<SWidget> SlateTitle = TitleWidget->TakeWidget();
            Primary = TitleWidget->GetPrimaryFocusWidget();
            return SNew(SDPIScaler)
                .DPIScale_Lambda([this]() -> float
                {
                    if (Owner.IsValid() && Owner->GetWorld())
                    {
                        if (UGameViewportClient* Viewport = Owner->GetWorld()->GetGameViewport())
                        {
                            FVector2D ViewportSize;
                            Viewport->GetViewportSize(ViewportSize);
                            if (ViewportSize.X > 0.f && ViewportSize.Y > 0.f)
                            {
                                return GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(
                                    FIntPoint(FMath::RoundToInt(ViewportSize.X), FMath::RoundToInt(ViewportSize.Y)));
                            }
                        }
                    }
                    return 1.f;
                })
                [
                    SlateTitle
                ];
        }
    }

    TSharedRef<SVerticalBox> Panel = SNew(SVerticalBox);
    if (bSettings)
    {
        const UFont* Medium = Owner.IsValid() ? Owner->GetTitleSettingsFont() : nullptr;
        const FSlateFontInfo HeadingFont = Medium ? FSlateFontInfo(Medium, 28) : UIFont(28);
        const FSlateFontInfo VolumeFont = Medium ? FSlateFontInfo(Medium, 21) : UIFont(21);
        Panel->AddSlot().AutoHeight()
        [
            Label(LOCTEXT("Settings", "設定"), HeadingFont, Amber)
        ];
        const TSharedRef<SSlider> Slider = AddVolumeControl(*Panel, VolumeFont, 16);
        Slider->SetRequiresControllerLock(false);
        Primary = Slider;
        Panel->AddSlot().AutoHeight().Padding(0, 14, 0, 0)
        [
            TitleButton(LOCTEXT("Back", "返回"), FOnClicked::CreateSP(this, &SKWOverlay::OnTitleSettings),
                Paper, HeadingFont)
        ];
    }
    else
    {
        const TSharedRef<SButton> Start = TitleButton(LOCTEXT("StartOption", "開始"),
            FOnClicked::CreateSP(this, &SKWOverlay::OnPrimary), Amber);
        Primary = Start;
        Panel->AddSlot().AutoHeight()[Start];
        Panel->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
        [
            TitleButton(LOCTEXT("Settings", "設定"), FOnClicked::CreateSP(this, &SKWOverlay::OnTitleSettings))
        ];
        Panel->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
        [
            TitleButton(LOCTEXT("Quit", "退出"), FOnClicked::CreateSP(this, &SKWOverlay::OnQuit))
        ];
    }

    if (bSettings)
    {
        return SNew(SOverlay)
            + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(56, 28, 24, 28)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                [
                    SNew(SBox).WidthOverride(244)[Panel]
                ]
            ];
    }

    return SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(56, 28, 24, 28)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
                [
                    Label(LOCTEXT("School", "校舍"), 21, Amber)
                ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2, 0, 0)
                [
                    SNew(STextBlock).Text(LOCTEXT("Title", "KEEP WATCHING"))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 54)).ColorAndOpacity(Paper)
                    .ShadowOffset(FVector2D(1, 2)).ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f))
                ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 38, 0, 0)
                [
                    SNew(SBox).WidthOverride(244)[Panel]
                ]
            ]
        ];
}

TSharedRef<SWidget> SKWOverlay::BuildMenu()
{
    if (UKWMenuWidget* Menu = Owner.IsValid() ? Owner->CreateMenuWidget() : nullptr)
    {
        TSharedRef<SWidget> View = Menu->TakeWidget();
        Primary = Menu->GetPrimaryFocusWidget();
        return View;
    }
    return SNullWidget::NullWidget;
}

TSharedRef<SSlider> SKWOverlay::AddVolumeControl(SVerticalBox& Panel, const FSlateFontInfo& Font, float TopPadding)
{
    Panel.AddSlot().AutoHeight().Padding(0, TopPadding, 0, 3)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1)[Label(LOCTEXT("Volume", "主音量"), Font, Paper)]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(STextBlock).Font(Font).ColorAndOpacity(Muted)
            .Text_Lambda([this] { return FText::AsPercent(Owner.IsValid() ? Owner->GetMasterVolume() : 0.f); })
        ]
    ];
    const TSharedRef<SSlider> Slider = SNew(SSlider)
        .StepSize(0.05f).SliderHandleColor(Amber).SliderBarColor(Muted)
        .Value_Lambda([this] { return Owner.IsValid() ? Owner->GetMasterVolume() : 0.f; })
        .OnValueChanged_Lambda([this](float V) { if (Owner.IsValid()) Owner->ChangeMasterVolume(V); })
        .OnMouseCaptureEnd_Lambda([this] { if (Owner.IsValid()) Owner->SaveMasterVolume(); })
        .OnControllerCaptureEnd_Lambda([this] { if (Owner.IsValid()) Owner->SaveMasterVolume(); });
    Panel.AddSlot().AutoHeight()
    [
        SNew(SBox).HeightOverride(24)[Slider]
    ];
    return Slider;
}

TSharedRef<SWidget> SKWOverlay::BuildPrompt()
{
    TSharedRef<SOverlay> Root = SNew(SOverlay)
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
                            if (Repair.HasFlashlightPrompt())
                            {
                                return LOCTEXT("PickUpFlashlight", "撿起手電筒");
                            }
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
                    .Visibility_Lambda([this] { return Owner.IsValid() && !Owner->GetInteraction().HasFlashlightPrompt() &&
                        Owner->GetInteraction().GetProgress() > 0.f
                        ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
                    [
                        SNew(SProgressBar).FillColorAndOpacity(Amber)
                        .Percent_Lambda([this]() -> TOptional<float>
                        { return Owner.IsValid() ? Owner->GetInteraction().GetProgress() : 0.f; })
                    ]
                ]
            ]
        ];

    if (Owner.IsValid())
    {
        if (UKWFlashlightWidget* FlashlightWidget = Owner->GetOrCreateFlashlightWidget())
        {
            Root->AddSlot()
                .HAlign(HAlign_Fill)
                .VAlign(VAlign_Fill)
                [
                    SNew(SDPIScaler)
                    .Visibility_Lambda([this]
                    {
                        return Owner.IsValid() && Owner->GetInteraction().IsFlashlightPickedUp()
                            ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                    })
                    .DPIScale_Lambda([this]() -> float
                    {
                        if (Owner.IsValid() && Owner->GetWorld())
                        {
                            if (UGameViewportClient* Viewport = Owner->GetWorld()->GetGameViewport())
                            {
                                FVector2D ViewportSize;
                                Viewport->GetViewportSize(ViewportSize);
                                if (ViewportSize.X > 0.f && ViewportSize.Y > 0.f)
                                {
                                    return GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(
                                        FIntPoint(FMath::RoundToInt(ViewportSize.X), FMath::RoundToInt(ViewportSize.Y)));
                                }
                            }
                        }
                        return 1.f;
                    })
                    [
                        FlashlightWidget->TakeWidget()
                    ]
                ];
        }
    }

    return Root;
}

#undef LOCTEXT_NAMESPACE
