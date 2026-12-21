#include "KWTitleWidget.h"
#include "KWPlayerController.h"
#include "Components/Button.h"
#include "Components/Image.h"

#if WITH_EDITOR
#include "AssetRegistryModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#endif

void UKWTitleWidget::InitializeTitle(AKWPlayerController* InOwner)
{
    OwnerController = InOwner;
}

void UKWTitleWidget::NativeConstruct()
{
    Super::NativeConstruct();

    if (StartButton)
    {
        StartButton->OnClicked.AddUniqueDynamic(this, &UKWTitleWidget::HandleStartClicked);
    }
    if (SettingsButton)
    {
        SettingsButton->OnClicked.AddUniqueDynamic(this, &UKWTitleWidget::HandleSettingsClicked);
    }
    if (QuitButton)
    {
        QuitButton->OnClicked.AddUniqueDynamic(this, &UKWTitleWidget::HandleQuitClicked);
    }
}

TSharedPtr<SWidget> UKWTitleWidget::GetPrimaryFocusWidget() const
{
    return StartButton ? StartButton->GetCachedWidget() : nullptr;
}

void UKWTitleWidget::HandleStartClicked()
{
    if (OwnerController.IsValid())
    {
        OwnerController->PlayOrResume();
    }
}

void UKWTitleWidget::HandleSettingsClicked()
{
    if (OwnerController.IsValid())
    {
        OwnerController->ToggleTitleSettings();
    }
}

void UKWTitleWidget::HandleQuitClicked()
{
    if (OwnerController.IsValid())
    {
        OwnerController->QuitFromTitle();
    }
}

#if WITH_EDITOR
namespace
{
    FButtonStyle MakeImageButtonStyle(UTexture2D* Texture, const FVector2D& Size)
    {
        FSlateBrush NormalBrush;
        NormalBrush.SetResourceObject(Texture);
        NormalBrush.ImageSize = Size;
        NormalBrush.DrawAs = ESlateBrushDrawType::Image;
        NormalBrush.TintColor = FSlateColor(FLinearColor(0.94f, 0.94f, 0.94f, 1.f));

        FSlateBrush HoveredBrush = NormalBrush;
        HoveredBrush.TintColor = FSlateColor(FLinearColor(1.0f, 0.72f, 0.38f, 1.f));

        FSlateBrush PressedBrush = NormalBrush;
        PressedBrush.TintColor = FSlateColor(FLinearColor(0.75f, 0.45f, 0.20f, 1.f));

        FButtonStyle Style;
        Style.SetNormal(NormalBrush)
             .SetHovered(HoveredBrush)
             .SetPressed(PressedBrush)
             .SetNormalPadding(FMargin(0.f))
             .SetPressedPadding(FMargin(0.f, 2.f, 0.f, 0.f));
        return Style;
    }
}

bool UKWTitleWidget::CreateOrUpdateTitleBlueprint()
{
    const FString PackagePath = TEXT("/Game/KeepWatchingArt/titles/WBP_TitleScreen");
    const FString AssetName = TEXT("WBP_TitleScreen");

    UTexture2D* TitleTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/titles/KW-title.KW-title"));
    UTexture2D* StartTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/titles/KW-select-01.KW-select-01"));
    UTexture2D* SettingsTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/titles/KW-select-02.KW-select-02"));
    UTexture2D* QuitTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/KeepWatchingArt/titles/KW-select-03.KW-select-03"));

    if (!TitleTex || !StartTex || !SettingsTex || !QuitTex)
    {
        UE_LOG(LogTemp, Error, TEXT("Failed to load one or more title textures from /Game/KeepWatchingArt/titles"));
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
        Factory->ParentClass = UKWTitleWidget::StaticClass();
        WidgetBP = Cast<UWidgetBlueprint>(Factory->FactoryCreateNew(
            UWidgetBlueprint::StaticClass(), Package, *AssetName, RF_Public | RF_Standalone, nullptr, GWarn));
        if (!WidgetBP)
        {
            UE_LOG(LogTemp, Error, TEXT("Failed to create WBP_TitleScreen WidgetBlueprint"));
            return false;
        }
        FAssetRegistryModule::AssetCreated(WidgetBP);
    }

    WidgetBP->ParentClass = UKWTitleWidget::StaticClass();
    UWidgetTree* Tree = WidgetBP->WidgetTree;
    if (!Tree)
    {
        UE_LOG(LogTemp, Error, TEXT("WBP_TitleScreen has no WidgetTree"));
        return false;
    }

    // Rebuild the widget tree cleanly so re-running produces a consistent layout.
    TArray<UWidget*> ExistingWidgets;
    Tree->GetAllWidgets(ExistingWidgets);
    for (UWidget* W : ExistingWidgets)
    {
        Tree->RemoveWidget(W);
    }

    UCanvasPanel* RootCanvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    Tree->RootWidget = RootCanvas;

    UVerticalBox* TitleStack = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TitleStack"));
    if (UCanvasPanelSlot* StackSlot = RootCanvas->AddChildToCanvas(TitleStack))
    {
        StackSlot->SetAnchors(FAnchors(0.f, 0.5f, 0.f, 0.5f));
        StackSlot->SetAlignment(FVector2D(0.f, 0.5f));
        StackSlot->SetPosition(FVector2D(96.f, 0.f));
        StackSlot->SetAutoSize(true);
    }

    UImage* TitleImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TitleImage"));
    {
        FSlateBrush TitleBrush;
        TitleBrush.SetResourceObject(TitleTex);
        TitleBrush.ImageSize = FVector2D(700.f, 309.f);
        TitleBrush.DrawAs = ESlateBrushDrawType::Image;
        TitleImg->SetBrush(TitleBrush);
    }
    if (UVerticalBoxSlot* TitleSlot = TitleStack->AddChildToVerticalBox(TitleImg))
    {
        TitleSlot->SetHorizontalAlignment(HAlign_Left);
        TitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 24.f));
    }

    UVerticalBox* ButtonsBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ButtonsBox"));
    if (UVerticalBoxSlot* ButtonsSlot = TitleStack->AddChildToVerticalBox(ButtonsBox))
    {
        ButtonsSlot->SetHorizontalAlignment(HAlign_Left);
    }

    const FVector2D ButtonSize(360.f, 180.f);
    const auto AddOptionButton = [&](const TCHAR* Name, UTexture2D* Texture, float TopPad)
    {
        UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
        Btn->WidgetStyle = MakeImageButtonStyle(Texture, ButtonSize);
        Btn->SetBackgroundColor(FLinearColor::White);
        if (UVerticalBoxSlot* BtnSlot = ButtonsBox->AddChildToVerticalBox(Btn))
        {
            BtnSlot->SetHorizontalAlignment(HAlign_Left);
            BtnSlot->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
        }
        return Btn;
    };

    AddOptionButton(TEXT("StartButton"), StartTex, 0.f);
    AddOptionButton(TEXT("SettingsButton"), SettingsTex, 0.f);
    AddOptionButton(TEXT("QuitButton"), QuitTex, 0.f);

    WidgetBP->MarkPackageDirty();
    FKismetEditorUtilities::CompileBlueprint(WidgetBP);

    const FString FilePath = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
    const bool bSaved = UPackage::SavePackage(Package, WidgetBP, RF_Public | RF_Standalone, *FilePath);
    if (!bSaved)
    {
        UE_LOG(LogTemp, Error, TEXT("Failed to save WBP_TitleScreen to %s"), *FilePath);
    }
    return bSaved;
}
#endif
