#include "KWMenuWidget.h"
#include "KWAchievementWidget.h"
#include "KWPlayerController.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"

#if WITH_EDITOR
#include "AssetRegistryModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#endif

FText UKWMenuWidget::FormatRunTime(float ElapsedSeconds)
{
    const int32 TotalMilliseconds = FMath::Max(0, FMath::FloorToInt(ElapsedSeconds * 1000.f));
    const int32 Minutes = TotalMilliseconds / 60000;
    const int32 Seconds = (TotalMilliseconds / 1000) % 60;
    const int32 Milliseconds = TotalMilliseconds % 1000;
    return FText::FromString(FString::Printf(TEXT("%02d:%02d:%03d"), Minutes, Seconds, Milliseconds));
}

void UKWMenuWidget::NativeConstruct()
{
    Super::NativeConstruct();
    AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer());
    if (RestartButton)
    {
        RestartButton->OnClicked.AddUniqueDynamic(this, &UKWMenuWidget::Restart);
    }
    if (ResumeButton)
    {
        ResumeButton->OnClicked.AddUniqueDynamic(this, &UKWMenuWidget::Resume);
    }
    if (MainMenuButton)
    {
        MainMenuButton->OnClicked.AddUniqueDynamic(this, &UKWMenuWidget::ReturnToMainMenu);
    }
    if (ResultImage)
    {
        for (UButton* Button : { RestartButton, MainMenuButton })
        {
            if (Button)
            {
                FButtonStyle Style = Button->WidgetStyle;
                Style.SetHovered(Style.Normal).SetPressedPadding(Style.NormalPadding);
                Button->SetStyle(Style);
                Button->OnHovered.AddUniqueDynamic(this, &UKWMenuWidget::UpdateResultButtonLabels);
                Button->OnUnhovered.AddUniqueDynamic(this, &UKWMenuWidget::UpdateResultButtonLabels);
            }
        }
        UpdateResultButtonLabels();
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

    if (MasterVolumeSlider && VolumePercent)
    {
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

    if (AnimatedContent)
    {
        IntroElapsed = 0.f;
        bPlayingIntro = true;
        ApplyIntroAnimation(0.f);
    }
}

void UKWMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (bPlayingIntro)
    {
        AdvanceIntroAnimation(FMath::Min(InDeltaTime, 0.05f));
    }
}

void UKWMenuWidget::UpdateResultButtonLabels()
{
    static const FSlateColor HoverColor(FLinearColor::FromSRGBColor(FColor(255, 196, 108)));
    for (UButton* Button : { RestartButton, MainMenuButton })
    {
        if (UTextBlock* Label = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr)
        {
            Label->SetColorAndOpacity(Button->IsHovered() ? HoverColor : FSlateColor(FLinearColor::White));
        }
    }
}

void UKWMenuWidget::AdvanceIntroAnimation(float DeltaSeconds)
{
    if (!AnimatedContent || !bPlayingIntro)
    {
        return;
    }
    IntroElapsed = FMath::Min(IntroElapsed + FMath::Max(0.f, DeltaSeconds), IntroDuration);
    const float Alpha = IntroDuration > 0.f ? (IntroElapsed / IntroDuration) : 1.f;
    ApplyIntroAnimation(Alpha);
    if (IntroElapsed >= IntroDuration)
    {
        bPlayingIntro = false;
    }
}

void UKWMenuWidget::ApplyIntroAnimation(float Alpha)
{
    if (!AnimatedContent)
    {
        return;
    }
    const float Clamped = FMath::Clamp(Alpha, 0.f, 1.f);
    const float Eased = 1.f - FMath::Pow(1.f - Clamped, 3.f);
    AnimatedContent->SetRenderOpacity(Eased);
    AnimatedContent->SetRenderTranslation(FVector2D(0.f, FMath::Lerp(IntroSlideOffset, 0.f, Eased)));
    if (Backdrop)
    {
        Backdrop->SetRenderOpacity(bFadeBackdrop ? Eased : 1.f);
    }
}

TSharedPtr<SWidget> UKWMenuWidget::GetPrimaryFocusWidget() const
{
    UButton* Primary = ResumeButton ? ResumeButton :
        (!ResultImage && MainMenuButton ? MainMenuButton : RestartButton);
    return Primary ? Primary->GetCachedWidget() : nullptr;
}

FLinearColor UKWMenuWidget::GetBackdropColor() const
{
    return Backdrop ? Backdrop->BrushColor * Backdrop->Background.GetTint(FWidgetStyle()) : FLinearColor::Transparent;
}

void UKWMenuWidget::ShowResults(const FKWAchievements& Results, float ElapsedSeconds, bool bInFadeBackdrop)
{
    bFadeBackdrop = bInFadeBackdrop;
    if (TimerText)
    {
        TimerText->SetText(FormatRunTime(ElapsedSeconds));
    }
    if (Achievements)
    {
        Achievements->ShowResults(Results);
    }
    if (bPlayingIntro)
    {
        ApplyIntroAnimation(GetIntroProgress());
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

void UKWMenuWidget::ReturnToMainMenu()
{
    if (AKWPlayerController* Player = Cast<AKWPlayerController>(GetOwningPlayer()))
    {
        Player->ReturnToTitleFromMenu();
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
    if (VolumePercent)
    {
        VolumePercent->SetText(FText::AsPercent(Value));
    }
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

#if WITH_EDITOR
namespace
{
    bool BuildResultScreenBlueprint(const FString& PackagePath, const FString& AssetName,
        UTexture2D* BannerTexture, UFont* UIFont, UClass* AchievementsClass, bool bIncludeAchievements)
    {
        const FString ObjectPath = PackagePath + TEXT(".") + AssetName;
        UWidgetBlueprint* WidgetBP = LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath);
        UPackage* Package = WidgetBP ? WidgetBP->GetOutermost() : CreatePackage(nullptr, *PackagePath);
        if (!Package)
        {
            return false;
        }
        Package->FullyLoad();

        if (!WidgetBP)
        {
            UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
            Factory->ParentClass = UKWMenuWidget::StaticClass();
            WidgetBP = Cast<UWidgetBlueprint>(Factory->FactoryCreateNew(
                UWidgetBlueprint::StaticClass(), Package, *AssetName, RF_Public | RF_Standalone, nullptr, GWarn));
            if (!WidgetBP)
            {
                UE_LOG(LogTemp, Error, TEXT("Failed to create %s"), *AssetName);
                return false;
            }
            FAssetRegistryModule::AssetCreated(WidgetBP);
        }

        WidgetBP->ParentClass = UKWMenuWidget::StaticClass();
        UWidgetTree* Tree = WidgetBP->WidgetTree;
        if (!Tree)
        {
            UE_LOG(LogTemp, Error, TEXT("%s has no WidgetTree"), *AssetName);
            return false;
        }

        TArray<UWidget*> ExistingWidgets;
        Tree->GetAllWidgets(ExistingWidgets);
        for (UWidget* W : ExistingWidgets)
        {
            Tree->RemoveWidget(W);
            W->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
        }
        Tree->RootWidget = nullptr;

        const FLinearColor GrayOverlay(0.06f, 0.06f, 0.065f, 0.68f);
        const FLinearColor Ink(0.025f, 0.036f, 0.039f, 1.f);
        const FLinearColor Paper(0.94f, 0.94f, 0.88f, 1.f);

        UCanvasPanel* ScreenCanvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ScreenCanvas"));
        Tree->RootWidget = ScreenCanvas;

        // Full-screen translucent gray overlay over the current game frame (no bounding box).
        UBorder* BackdropBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
        BackdropBorder->bIsVariable = true;
        BackdropBorder->SetBrushColor(GrayOverlay);
        BackdropBorder->SetPadding(FMargin(0.f));
        if (UCanvasPanelSlot* BackdropSlot = ScreenCanvas->AddChildToCanvas(BackdropBorder))
        {
            BackdropSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
            BackdropSlot->SetOffsets(FMargin(0.f));
        }

        // Transparent centered layout container with generous safe margins.
        UBorder* ContentBounds = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ContentBounds"));
        ContentBounds->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
        ContentBounds->SetPadding(FMargin(48.f, 36.f, 48.f, 36.f));
        ContentBounds->SetHorizontalAlignment(HAlign_Center);
        ContentBounds->SetVerticalAlignment(VAlign_Center);
        if (UCanvasPanelSlot* BoundsSlot = ScreenCanvas->AddChildToCanvas(ContentBounds))
        {
            BoundsSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
            BoundsSlot->SetOffsets(FMargin(0.f));
        }

        UScaleBox* FitToViewport = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("FitToViewport"));
        FitToViewport->SetStretch(EStretch::ScaleToFit);
        FitToViewport->SetStretchDirection(EStretchDirection::DownOnly);
        if (UBorderSlot* BoundsBorderSlot = Cast<UBorderSlot>(ContentBounds->AddChild(FitToViewport)))
        {
            BoundsBorderSlot->SetHorizontalAlignment(HAlign_Center);
            BoundsBorderSlot->SetVerticalAlignment(VAlign_Center);
            BoundsBorderSlot->SetPadding(FMargin(48.f, 36.f, 48.f, 36.f));
        }

        UVerticalBox* AnimatedStack = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("AnimatedContent"));
        AnimatedStack->bIsVariable = true;
        if (UScaleBoxSlot* ScaleSlot = Cast<UScaleBoxSlot>(FitToViewport->AddChild(AnimatedStack)))
        {
            ScaleSlot->SetHorizontalAlignment(HAlign_Center);
            ScaleSlot->SetVerticalAlignment(VAlign_Center);
        }

        // 1. Custom result PNG banner at top (select-02 / select-03: 1667x938 -> 660x371 preserving aspect ratio).
        // Negative vertical padding trims the PNG's transparent top/bottom margins so visual spacing stays balanced.
        constexpr float BannerWidth = 660.f;
        constexpr float BannerHeight = 371.f;
        UImage* BannerImage = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ResultImage"));
        BannerImage->bIsVariable = true;
        {
            FSlateBrush BannerBrush;
            BannerBrush.SetResourceObject(BannerTexture);
            BannerBrush.ImageSize = FVector2D(BannerWidth, BannerHeight);
            BannerBrush.DrawAs = ESlateBrushDrawType::Image;
            BannerImage->SetBrush(BannerBrush);
        }
        if (UVerticalBoxSlot* BannerSlot = AnimatedStack->AddChildToVerticalBox(BannerImage))
        {
            BannerSlot->SetHorizontalAlignment(HAlign_Center);
            BannerSlot->SetPadding(FMargin(0.f, -72.f, 0.f, bIncludeAchievements ? -62.f : -54.f));
        }

        // 2. In-game timer in mm:ss:ms format.
        UTextBlock* TimerLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TimerText"));
        TimerLabel->bIsVariable = true;
        TimerLabel->SetText(FText::FromString(TEXT("00:00:000")));
        TimerLabel->SetColorAndOpacity(FSlateColor(Paper));
        TimerLabel->SetFont(FSlateFontInfo(UIFont, 52, TEXT("Regular")));
        TimerLabel->SetShadowOffset(FVector2D(1.f, 2.f));
        TimerLabel->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.72f));
        TimerLabel->SetJustification(ETextJustify::Center);
        if (UVerticalBoxSlot* TimerSlot = AnimatedStack->AddChildToVerticalBox(TimerLabel))
        {
            TimerSlot->SetHorizontalAlignment(HAlign_Center);
            TimerSlot->SetPadding(FMargin(0.f, 0.f, 0.f, bIncludeAchievements ? 32.f : 44.f));
        }

        // 3. Achievements row (Win screen only).
        if (bIncludeAchievements && AchievementsClass)
        {
            USizeBox* AchievementsBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("AchievementsBox"));
            AchievementsBox->SetWidthOverride(600.f);
            UKWAchievementWidget* AchievementsWidget = Tree->ConstructWidget<UKWAchievementWidget>(
                AchievementsClass, TEXT("Achievements"));
            AchievementsWidget->bIsVariable = true;
            AchievementsBox->AddChild(AchievementsWidget);
            if (UVerticalBoxSlot* AchievementsSlot = AnimatedStack->AddChildToVerticalBox(AchievementsBox))
            {
                AchievementsSlot->SetHorizontalAlignment(HAlign_Center);
                AchievementsSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 40.f));
            }
        }

        // 4. Bottom action buttons ("重新開始" and "回到主畫面"), matching the banner width and Pause screen shading.
        USizeBox* ButtonRowBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ButtonRowBox"));
        ButtonRowBox->SetWidthOverride(BannerWidth);
        UHorizontalBox* ButtonRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ButtonRow"));
        ButtonRowBox->AddChild(ButtonRow);
        if (UVerticalBoxSlot* RowSlot = AnimatedStack->AddChildToVerticalBox(ButtonRowBox))
        {
            RowSlot->SetHorizontalAlignment(HAlign_Center);
            RowSlot->SetPadding(FMargin(0.f));
        }

        const auto AddActionButton = [&](const TCHAR* BoxName, const TCHAR* BtnName, const TCHAR* LabelName,
            const FText& LabelText, const FLinearColor& ButtonBgColor, const FLinearColor& TextColor, const FMargin& SlotPadding)
        {
            USizeBox* BtnBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), BoxName);
            BtnBox->SetHeightOverride(66.f);

            // Keep UE4's default UButton WidgetStyle so the bevel/hover/pressed shading matches WBP_PauseScreen.
            UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), BtnName);
            Btn->bIsVariable = true;
            Btn->SetBackgroundColor(ButtonBgColor);

            UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), LabelName);
            Label->SetText(LabelText);
            Label->SetColorAndOpacity(FSlateColor(TextColor));
            Label->SetFont(FSlateFontInfo(UIFont, 26, TEXT("Regular")));
            Label->SetJustification(ETextJustify::Center);

            if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(Btn->AddChild(Label)))
            {
                BtnSlot->SetHorizontalAlignment(HAlign_Center);
                BtnSlot->SetVerticalAlignment(VAlign_Center);
                BtnSlot->SetPadding(FMargin(22.f, 10.f));
            }

            BtnBox->AddChild(Btn);
            if (UHorizontalBoxSlot* HSlot = ButtonRow->AddChildToHorizontalBox(BtnBox))
            {
                HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                HSlot->SetHorizontalAlignment(HAlign_Fill);
                HSlot->SetVerticalAlignment(VAlign_Center);
                HSlot->SetPadding(SlotPadding);
            }
        };

        const FLinearColor PausePrimaryBg(0.88f, 0.54f, 0.22f, 1.f);
        const FLinearColor PauseSecondaryBg(0.19f, 0.23f, 0.23f, 1.f);
        const FLinearColor PausePaper(0.90f, 0.90f, 0.81f, 1.f);

        AddActionButton(TEXT("RestartButtonBox"), TEXT("RestartButton"), TEXT("RestartButtonLabel"),
            FText::FromString(TEXT("\u91CD\u65B0\u958B\u59CB")), PausePrimaryBg, Ink, FMargin(0.f, 0.f, 12.f, 0.f));
        AddActionButton(TEXT("MainMenuButtonBox"), TEXT("MainMenuButton"), TEXT("MainMenuButtonLabel"),
            FText::FromString(TEXT("\u56DE\u5230\u4E3B\u756B\u9762")), PauseSecondaryBg, PausePaper, FMargin(12.f, 0.f, 0.f, 0.f));

        WidgetBP->MarkPackageDirty();
        FKismetEditorUtilities::CompileBlueprint(WidgetBP);

        const FString FilePath = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
        const bool bSaved = UPackage::SavePackage(Package, WidgetBP, RF_Public | RF_Standalone, *FilePath);
        if (!bSaved)
        {
            UE_LOG(LogTemp, Error, TEXT("Failed to save %s to %s"), *AssetName, *FilePath);
        }
        return bSaved;
    }
}

bool UKWMenuWidget::CreateOrUpdateResultBlueprints()
{
    UTexture2D* WinTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/Menus/select-02.select-02"));
    UTexture2D* LossTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/Menus/select-03.select-03"));
    UFont* UIFont = LoadObject<UFont>(nullptr, TEXT("/Game/KeepWatchingArt/Menus/F_KeepWatchingUI.F_KeepWatchingUI"));
    UClass* AchievementsClass = LoadClass<UKWAchievementWidget>(nullptr,
        TEXT("/Game/KeepWatchingArt/Achievements/WBP_Achievements.WBP_Achievements_C"));

    if (!LossTexture || !WinTexture || !UIFont || !AchievementsClass)
    {
        UE_LOG(LogTemp, Error,
            TEXT("Missing asset for result blueprints: Loss=%d Win=%d Font=%d Achievements=%d"),
            LossTexture != nullptr, WinTexture != nullptr, UIFont != nullptr, AchievementsClass != nullptr);
        return false;
    }

    // Ensure F_KeepWatchingUI falls back to DroidSansFallback for CJK characters not in the KeepWatchingUI subset.
    if (UFont* RobotoFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto")))
    {
        if (UIFont->CompositeFont.FallbackTypeface.Typeface.Fonts.Num() == 0 &&
            RobotoFont->CompositeFont.FallbackTypeface.Typeface.Fonts.Num() > 0)
        {
            UIFont->CompositeFont.FallbackTypeface = RobotoFont->CompositeFont.FallbackTypeface;
            UIFont->MarkPackageDirty();
            UPackage* FontPkg = UIFont->GetOutermost();
            const FString FontFile = FPackageName::LongPackageNameToFilename(
                FontPkg->GetName(), FPackageName::GetAssetPackageExtension());
            UPackage::SavePackage(FontPkg, UIFont, RF_Public | RF_Standalone, *FontFile);
        }
    }

    const bool bLossOk = BuildResultScreenBlueprint(
        TEXT("/Game/KeepWatchingArt/Menus/WBP_CaughtScreen"), TEXT("WBP_CaughtScreen"),
        LossTexture, UIFont, nullptr, false);
    const bool bWinOk = BuildResultScreenBlueprint(
        TEXT("/Game/KeepWatchingArt/Menus/WBP_EscapeScreen"), TEXT("WBP_EscapeScreen"),
        WinTexture, UIFont, AchievementsClass, true);
    return bLossOk && bWinOk;
}

bool UKWMenuWidget::UpdatePauseAndGhostBlueprints()
{
    bool bPauseOk = false;
    if (UWidgetBlueprint* PauseBP = LoadObject<UWidgetBlueprint>(
        nullptr, TEXT("/Game/KeepWatchingArt/Menus/WBP_PauseScreen.WBP_PauseScreen")))
    {
        if (UWidgetTree* Tree = PauseBP->WidgetTree)
        {
            UButton* TopButton = Cast<UButton>(Tree->FindWidget(TEXT("ResumeButton")));
            if (!TopButton)
            {
                TopButton = Cast<UButton>(Tree->FindWidget(TEXT("MainMenuButton")));
            }
            if (TopButton)
            {
                if (TopButton->GetFName() != TEXT("MainMenuButton"))
                {
                    TopButton->Rename(TEXT("MainMenuButton"), Tree, REN_DontCreateRedirectors | REN_NonTransactional);
                }
                TopButton->bIsVariable = true;
                if (UTextBlock* Label = Cast<UTextBlock>(TopButton->GetContent()))
                {
                    if (Label->GetFName() != TEXT("MainMenuButtonLabel"))
                    {
                        Label->Rename(TEXT("MainMenuButtonLabel"), Tree, REN_DontCreateRedirectors | REN_NonTransactional);
                    }
                    Label->SetText(FText::FromString(TEXT("\u56DE\u5230\u4E3B\u756B\u9762")));
                }
                PauseBP->MarkPackageDirty();
                FKismetEditorUtilities::CompileBlueprint(PauseBP);
                UPackage* Package = PauseBP->GetOutermost();
                const FString FilePath = FPackageName::LongPackageNameToFilename(
                    Package->GetName(), FPackageName::GetAssetPackageExtension());
                bPauseOk = UPackage::SavePackage(Package, PauseBP, RF_Public | RF_Standalone, *FilePath);
            }
        }
    }

    bool bGhostOk = false;
    if (UBlueprint* GhostBP = LoadObject<UBlueprint>(
        nullptr, TEXT("/Game/GhostAI/BP_GhostCharacter.BP_GhostCharacter")))
    {
        bool bRemoved = false;
        for (UEdGraph* Graph : GhostBP->UbergraphPages)
        {
            if (!Graph)
            {
                continue;
            }
            TArray<UEdGraphNode*> NodesToRemove;
            for (UEdGraphNode* Node : Graph->Nodes)
            {
                if (!Node)
                {
                    continue;
                }
                UEdGraphPin* InStringPin = Node->FindPin(TEXT("InString"));
                if (InStringPin && InStringPin->DefaultValue.Equals(TEXT("Game Over"), ESearchCase::IgnoreCase))
                {
                    UEdGraphPin* ExecPin = Node->FindPin(TEXT("execute"));
                    UEdGraphPin* ThenPin = Node->FindPin(TEXT("then"));
                    if (ExecPin && ThenPin)
                    {
                        TArray<UEdGraphPin*> Sources = ExecPin->LinkedTo;
                        TArray<UEdGraphPin*> Targets = ThenPin->LinkedTo;
                        Node->BreakAllNodeLinks();
                        for (UEdGraphPin* Source : Sources)
                        {
                            for (UEdGraphPin* Target : Targets)
                            {
                                Source->MakeLinkTo(Target);
                            }
                        }
                    }
                    else
                    {
                        Node->BreakAllNodeLinks();
                    }
                    NodesToRemove.Add(Node);
                }
            }
            for (UEdGraphNode* Node : NodesToRemove)
            {
                Graph->RemoveNode(Node);
                bRemoved = true;
            }
        }
        if (bRemoved)
        {
            GhostBP->MarkPackageDirty();
            FKismetEditorUtilities::CompileBlueprint(GhostBP);
            UPackage* Package = GhostBP->GetOutermost();
            const FString FilePath = FPackageName::LongPackageNameToFilename(
                Package->GetName(), FPackageName::GetAssetPackageExtension());
            bGhostOk = UPackage::SavePackage(Package, GhostBP, RF_Public | RF_Standalone, *FilePath);
        }
        else
        {
            bGhostOk = true;
        }
    }

    return bPauseOk && bGhostOk;
}
#endif
