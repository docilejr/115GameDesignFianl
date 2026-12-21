#include "KWFlashlightWidget.h"
#include "KWFuseInteraction.h"
#include "KWPlayerController.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

#if WITH_EDITOR
#include "AssetRegistryModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#endif

void UKWFlashlightWidget::InitializeFlashlightHUD(AKWPlayerController* InOwner)
{
    OwnerController = InOwner;
    RefreshBatteryDisplay();
}

void UKWFlashlightWidget::NativeConstruct()
{
    Super::NativeConstruct();
    RefreshBatteryDisplay();
}

void UKWFlashlightWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    RefreshBatteryDisplay();
}

void UKWFlashlightWidget::RefreshBatteryDisplay()
{
    float BatteryPercent = 1.f;
    bool bIsFlashlightOn = false;
    if (OwnerController.IsValid())
    {
        const UKWFuseInteraction& Interaction = OwnerController->GetInteraction();
        BatteryPercent = Interaction.GetFlashlightBatteryPercent();
        bIsFlashlightOn = Interaction.IsFlashlightOn();
    }
    OnBatteryUpdated(BatteryPercent, bIsFlashlightOn);
}

void UKWFlashlightWidget::OnBatteryUpdated_Implementation(float BatteryPercent, bool bIsFlashlightOn)
{
    const float Clamped = FMath::Clamp(BatteryPercent, 0.f, 1.f);
    const bool bLow = Clamped <= LowBatteryThreshold;
    const FLinearColor ActiveBarColor = bLow ? LowBatteryColor : NormalBarColor;

    if (FlashlightIcon)
    {
        FlashlightIcon->SetColorAndOpacity(bIsFlashlightOn ? IconOnTint : IconOffTint);
    }

    if (BatteryBar)
    {
        const bool bRightToLeft = BatteryBar->BarFillType == EProgressBarFillType::RightToLeft;
        const float MappedPercent = KWFlashlightBattery::MappedFillPercent(Clamped, FillMinU, FillMaxU, bRightToLeft);
        BatteryBar->SetPercent(MappedPercent);
        BatteryBar->SetFillColorAndOpacity(ActiveBarColor);
    }

    if (BatteryPercentText)
    {
        const int32 WholePercent = Clamped <= 0.f ? 0 : FMath::Clamp(FMath::CeilToInt(Clamped * 100.f), 1, 100);
        BatteryPercentText->SetText(FText::Format(FText::FromString(TEXT("{0}%")), FText::AsNumber(WholePercent)));
        BatteryPercentText->SetColorAndOpacity(FSlateColor(ActiveBarColor));
    }
}

#if WITH_EDITOR
bool UKWFlashlightWidget::CreateOrUpdateFlashlightBlueprint()
{
    const FString PackagePath = TEXT("/Game/KeepWatchingArt/Flashlight/WBP_FlashlightHUD");
    const FString AssetName = TEXT("WBP_FlashlightHUD");

    UTexture2D* IconTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/Flashlight/KW-Flash-01.KW-Flash-01"));
    UTexture2D* FrameTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/Flashlight/KW-Flash-02.KW-Flash-02"));
    UTexture2D* FillTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/Flashlight/KW-Flash-03.KW-Flash-03"));
    UFont* RobotoFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));

    if (!IconTex || !FrameTex || !FillTex)
    {
        UE_LOG(LogTemp, Error, TEXT("Failed to load KW-Flash-01..03 textures from /Game/KeepWatchingArt/Flashlight"));
        return false;
    }

    UPackage* Package = CreatePackage(nullptr, *PackagePath);
    if (!Package)
    {
        return false;
    }
    Package->FullyLoad();

    UWidgetBlueprint* WidgetBP = FindObject<UWidgetBlueprint>(Package, *AssetName);
    if (!WidgetBP)
    {
        UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
        Factory->ParentClass = UKWFlashlightWidget::StaticClass();
        WidgetBP = Cast<UWidgetBlueprint>(Factory->FactoryCreateNew(
            UWidgetBlueprint::StaticClass(), Package, *AssetName, RF_Public | RF_Standalone, nullptr, GWarn));
        if (!WidgetBP)
        {
            UE_LOG(LogTemp, Error, TEXT("Failed to create WBP_FlashlightHUD WidgetBlueprint"));
            return false;
        }
        FAssetRegistryModule::AssetCreated(WidgetBP);
    }

    WidgetBP->ParentClass = UKWFlashlightWidget::StaticClass();
    UWidgetTree* Tree = WidgetBP->WidgetTree;
    if (!Tree)
    {
        UE_LOG(LogTemp, Error, TEXT("WBP_FlashlightHUD has no WidgetTree"));
        return false;
    }

    TArray<UWidget*> ExistingWidgets;
    Tree->GetAllWidgets(ExistingWidgets);
    for (UWidget* W : ExistingWidgets)
    {
        Tree->RemoveWidget(W);
    }

    UCanvasPanel* RootCanvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    Tree->RootWidget = RootCanvas;

    // Top-right HUD stack with generous margin from the top and right edges of the screen.
    UVerticalBox* FlashlightPanel = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FlashlightPanel"));
    if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(FlashlightPanel))
    {
        PanelSlot->SetAnchors(FAnchors(1.f, 0.f, 1.f, 0.f));
        PanelSlot->SetAlignment(FVector2D(1.f, 0.f));
        PanelSlot->SetPosition(FVector2D(-48.f, 40.f));
        PanelSlot->SetAutoSize(true);
    }

    // 1. Top: Flashlight icon (KW-Flash-01, 1879x2084 aspect ratio).
    UImage* IconImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("FlashlightIcon"));
    {
        FSlateBrush IconBrush;
        IconBrush.SetResourceObject(IconTex);
        IconBrush.ImageSize = FVector2D(54.f, 60.f);
        IconBrush.DrawAs = ESlateBrushDrawType::Image;
        IconImg->SetBrush(IconBrush);
        IconImg->SetColorAndOpacity(FLinearColor(1.0f, 0.96f, 0.86f, 1.f));
    }
    if (UVerticalBoxSlot* IconSlot = FlashlightPanel->AddChildToVerticalBox(IconImg))
    {
        IconSlot->SetHorizontalAlignment(HAlign_Center);
        IconSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
    }

    // 2. Middle: Dynamic battery indicator (KW-Flash-02 outline + KW-Flash-03 fill bars, 1879x1439 aspect ratio).
    USizeBox* BatteryBarBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BatteryBarBox"));
    BatteryBarBox->SetWidthOverride(96.f);
    BatteryBarBox->SetHeightOverride(73.5f);

    UProgressBar* ProgressBar = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("BatteryBar"));
    {
        FSlateBrush BgBrush;
        BgBrush.SetResourceObject(FrameTex);
        BgBrush.ImageSize = FVector2D(96.f, 73.5f);
        BgBrush.DrawAs = ESlateBrushDrawType::Image;
        BgBrush.TintColor = FSlateColor(FLinearColor(0.95f, 0.95f, 0.90f, 1.f));

        FSlateBrush FillBrush;
        FillBrush.SetResourceObject(FillTex);
        FillBrush.ImageSize = FVector2D(96.f, 73.5f);
        FillBrush.DrawAs = ESlateBrushDrawType::Image;
        FillBrush.TintColor = FSlateColor(FLinearColor::White);

        ProgressBar->WidgetStyle.SetBackgroundImage(BgBrush);
        ProgressBar->WidgetStyle.SetFillImage(FillBrush);
        ProgressBar->BarFillType = EProgressBarFillType::RightToLeft;
        ProgressBar->SetFillColorAndOpacity(FLinearColor(0.95f, 0.95f, 0.90f, 1.f));
        ProgressBar->SetPercent(KWFlashlightBattery::MappedFillPercent(1.f, 0.2581f, 0.7988f, true));
    }
    BatteryBarBox->AddChild(ProgressBar);

    if (UVerticalBoxSlot* BarSlot = FlashlightPanel->AddChildToVerticalBox(BatteryBarBox))
    {
        BarSlot->SetHorizontalAlignment(HAlign_Center);
        BarSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
    }

    // 3. Bottom: Percentage text of battery remaining.
    UTextBlock* PercentText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BatteryPercentText"));
    PercentText->SetText(FText::FromString(TEXT("100%")));
    PercentText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.95f, 0.90f, 1.f)));
    PercentText->SetJustification(ETextJustify::Center);
    PercentText->SetShadowOffset(FVector2D(1.f, 2.f));
    PercentText->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f));
    if (RobotoFont)
    {
        PercentText->SetFont(FSlateFontInfo(RobotoFont, 20, FName(TEXT("Bold"))));
    }

    if (UVerticalBoxSlot* TextSlot = FlashlightPanel->AddChildToVerticalBox(PercentText))
    {
        TextSlot->SetHorizontalAlignment(HAlign_Center);
        TextSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 0.f));
    }

    WidgetBP->MarkPackageDirty();
    FKismetEditorUtilities::CompileBlueprint(WidgetBP);

    const FString FilePath = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
    const bool bSaved = UPackage::SavePackage(Package, WidgetBP, RF_Public | RF_Standalone, *FilePath);
    if (!bSaved)
    {
        UE_LOG(LogTemp, Error, TEXT("Failed to save WBP_FlashlightHUD to %s"), *FilePath);
    }
    return bSaved;
}
#endif
