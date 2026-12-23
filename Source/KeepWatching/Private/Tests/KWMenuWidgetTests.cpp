#include "KWMenuWidget.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "KWAchievementWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWMenuWidgetTest, "KeepWatching.UI.PauseAndEndScreens",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWMenuWidgetTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Zero elapsed formats as 00:00:000"),
        UKWMenuWidget::FormatRunTime(0.f).ToString(), FString(TEXT("00:00:000")));
    TestEqual(TEXT("Negative elapsed clamps to 00:00:000"),
        UKWMenuWidget::FormatRunTime(-3.5f).ToString(), FString(TEXT("00:00:000")));
    TestEqual(TEXT("Elapsed formats as mm:ss:ms"),
        UKWMenuWidget::FormatRunTime(65.432f).ToString(), FString(TEXT("01:05:432")));
    TestEqual(TEXT("Sub-100ms pads with leading zeros"),
        UKWMenuWidget::FormatRunTime(125.007f).ToString(), FString(TEXT("02:05:007")));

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
        Menu->ShowResults({ bWon, false, bWon }, 73.259f, true);
        const TSharedRef<SWidget> View = Menu->TakeWidget();

        UButton* Restart = Cast<UButton>(Menu->GetWidgetFromName(TEXT("RestartButton")));
        UButton* Resume = Cast<UButton>(Menu->GetWidgetFromName(TEXT("ResumeButton")));
        UButton* MainMenu = Cast<UButton>(Menu->GetWidgetFromName(TEXT("MainMenuButton")));
        TestTrue(TEXT("Restart is wired"), Restart && Restart->OnClicked.IsBound());
        TestTrue(TEXT("Only pause offers resume"), bPause ? Resume && Resume->OnClicked.IsBound() : !Resume);
        TestTrue(TEXT("End screens offer return to main menu"),
            bPause ? !MainMenu : (MainMenu && MainMenu->OnClicked.IsBound()));

        UButton* Primary = bPause ? Resume : Restart;
        TestTrue(TEXT("Keyboard focus starts on the primary button"), Primary &&
            Menu->GetPrimaryFocusWidget().IsValid() && Menu->GetPrimaryFocusWidget() == Primary->GetCachedWidget());

        USlider* Slider = Cast<USlider>(Menu->GetWidgetFromName(TEXT("MasterVolumeSlider")));
        UTextBlock* Percent = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("VolumePercent")));
        if (bPause)
        {
            if (!Slider || !Percent) return false;
            Slider->OnValueChanged.Broadcast(0.35f);
            TestTrue(TEXT("Volume label updates"), Percent->GetText().EqualTo(FText::AsPercent(0.35f)));
            TestTrue(TEXT("Volume changes save for mouse and controller"),
                Slider->OnMouseCaptureEnd.IsBound() && Slider->OnControllerCaptureEnd.IsBound());
            TestNull(TEXT("Pause screen does not show achievements"), Menu->GetWidgetFromName(TEXT("Achievements")));
        }
        else
        {
            TestNull(TEXT("End screens omit volume slider"), Slider);
            TestNull(TEXT("End screens omit volume label"), Percent);
            TestNull(TEXT("End screens have no MenuPanel bounding box"), Menu->GetWidgetFromName(TEXT("MenuPanel")));

            for (UButton* Button : { Restart, MainMenu })
            {
                UTextBlock* Caption = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
                TestNotNull(TEXT("Result button has a text label"), Caption);
                if (!Caption)
                {
                    return false;
                }
                TestTrue(TEXT("Pressing a result button keeps the label in place"),
                    Button->WidgetStyle.PressedPadding == Button->WidgetStyle.NormalPadding);
                const auto SlateButton = Button->GetCachedWidget();
                if (!SlateButton.IsValid())
                {
                    AddError(TEXT("Result button has no Slate widget"));
                    return false;
                }
                const FPointerEvent PointerEvent;
                TestEqual(TEXT("Result label starts white"),
                    Caption->ColorAndOpacity.GetSpecifiedColor(), FLinearColor::White);
                SlateButton->OnMouseEnter(SlateButton->GetCachedGeometry(), PointerEvent);
                TestEqual(TEXT("Hovered result label turns orange"),
                    Caption->ColorAndOpacity.GetSpecifiedColor(),
                    FLinearColor::FromSRGBColor(FColor(255, 196, 108)));
                SlateButton->OnMouseLeave(PointerEvent);
                TestEqual(TEXT("Result label returns to white"),
                    Caption->ColorAndOpacity.GetSpecifiedColor(), FLinearColor::White);
            }

            UImage* Banner = Cast<UImage>(Menu->GetWidgetFromName(TEXT("ResultImage")));
            TestNotNull(TEXT("End screen has custom result banner image"), Banner);
            if (Banner)
            {
                UTexture2D* Tex = Cast<UTexture2D>(Banner->Brush.GetResourceObject());
                TestNotNull(TEXT("Result banner has texture"), Tex);
                if (Tex)
                {
                    TestEqual(TEXT("Result banner uses expected texture"), Tex->GetName(),
                        bWon ? FString(TEXT("select-02")) : FString(TEXT("select-03")));
                }
            }

            UTextBlock* Timer = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("TimerText")));
            TestNotNull(TEXT("End screen has timer text"), Timer);
            if (Timer)
            {
                TestEqual(TEXT("Timer shows mm:ss:ms"), Timer->GetText().ToString(), FString(TEXT("01:13:259")));
            }

            auto* Results = Cast<UKWAchievementWidget>(Menu->GetWidgetFromName(TEXT("Achievements")));
            TestEqual(TEXT("Only win screen shows achievements"), Results != nullptr, bWon);
            if (Results)
            {
                UImage* Star = Cast<UImage>(Results->GetWidgetFromName(TEXT("EyeStar")));
                TestTrue(TEXT("The nested widget received the run result"),
                    Star && (Star->ColorAndOpacity == FLinearColor::White));
            }

            UBorder* Backdrop = Cast<UBorder>(Menu->GetWidgetFromName(TEXT("Backdrop")));
            TestNotNull(TEXT("End screen has an overlay backdrop"), Backdrop);
            if (Backdrop)
            {
                TestTrue(TEXT("Backdrop is semi-transparent"),
                    Backdrop->BrushColor.A > 0.2f && Backdrop->BrushColor.A < 0.95f);
            }

            UWidget* Animated = Menu->GetWidgetFromName(TEXT("AnimatedContent"));
            TestNotNull(TEXT("End screen has animated content container"), Animated);
            if (Animated)
            {
                TestEqual(TEXT("Intro starts at 0 opacity"), Animated->RenderOpacity, 0.f);
                TestTrue(TEXT("Intro starts offset below final position"), Animated->RenderTransform.Translation.Y > 0.f);

                Menu->AdvanceIntroAnimation(0.15f);
                TestTrue(TEXT("Intro opacity progresses mid-animation"),
                    Animated->RenderOpacity > 0.f && Animated->RenderOpacity < 1.f);
                TestTrue(TEXT("Intro translation glides upward mid-animation"),
                    Animated->RenderTransform.Translation.Y > 0.f &&
                    Animated->RenderTransform.Translation.Y < UKWMenuWidget::IntroSlideOffset);

                Menu->AdvanceIntroAnimation(0.15f);
                TestEqual(TEXT("Intro ends at 100% opacity at 0.3s"), Animated->RenderOpacity, 1.f);
                TestEqual(TEXT("Intro ends at Y=0 at 0.3s"), Animated->RenderTransform.Translation.Y, 0.f);
            }
        }
    }
    return true;
}
#endif
