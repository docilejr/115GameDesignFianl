#include "KWMenuWidget.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "KWAchievementWidget.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWMenuWidgetTest, "KeepWatching.UI.PauseAndEndScreens",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWMenuWidgetTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    for (const FString& Name : { FString(TEXT("Pause")), FString(TEXT("Caught")), FString(TEXT("Escape")) })
    {
        const FString Path = FString::Printf(TEXT("/Game/KeepWatchingArt/Menus/WBP_%sScreen.WBP_%sScreen_C"),
            *Name, *Name);
        UClass* Class = LoadClass<UKWMenuWidget>(nullptr, *Path);
        TestNotNull(*Path, Class);
        if (!Class) return false;
        UKWMenuWidget* Menu = CreateWidget<UKWMenuWidget>(World, Class);
        TestNotNull(TEXT("Menu instance"), Menu);
        if (!Menu) return false;
        const bool bPause = Name == TEXT("Pause");
        const bool bWon = Name == TEXT("Escape");
        Menu->ShowResults({ bWon, false, bWon });
        const TSharedRef<SWidget> View = Menu->TakeWidget();
        UButton* Restart = Cast<UButton>(Menu->GetWidgetFromName(TEXT("RestartButton")));
        UButton* Resume = Cast<UButton>(Menu->GetWidgetFromName(TEXT("ResumeButton")));
        TestTrue(TEXT("Restart is wired"), Restart && Restart->OnClicked.IsBound());
        TestTrue(TEXT("Only pause offers resume"), bPause ? Resume && Resume->OnClicked.IsBound() : !Resume);
        UButton* Primary = bPause ? Resume : Restart;
        TestTrue(TEXT("Keyboard focus starts on the primary button"), Primary &&
            Menu->GetPrimaryFocusWidget().IsValid() && Menu->GetPrimaryFocusWidget() == Primary->GetCachedWidget());
        USlider* Slider = Cast<USlider>(Menu->GetWidgetFromName(TEXT("MasterVolumeSlider")));
        UTextBlock* Percent = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("VolumePercent")));
        if (!Slider || !Percent) return false;
        Slider->OnValueChanged.Broadcast(0.35f);
        TestTrue(TEXT("Volume label updates"), Percent->GetText().EqualTo(FText::AsPercent(0.35f)));
        TestTrue(TEXT("Volume changes save for mouse and controller"),
            Slider->OnMouseCaptureEnd.IsBound() && Slider->OnControllerCaptureEnd.IsBound());
        auto* Results = Cast<UKWAchievementWidget>(Menu->GetWidgetFromName(TEXT("Achievements")));
        TestEqual(TEXT("Only the two endings show stars"), Results != nullptr, !bPause);
        if (Results)
        {
            UImage* Star = Cast<UImage>(Results->GetWidgetFromName(TEXT("EyeStar")));
            TestTrue(TEXT("The nested widget received the run result"),
                Star && (Star->ColorAndOpacity == FLinearColor::White) == bWon);
        }
    }
    return true;
}
#endif
