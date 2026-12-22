#include "KWAchievementWidget.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/Image.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWAchievementTest, "KeepWatching.Achievements.RunResults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWAchievementTest::RunTest(const FString& Parameters)
{
    FKWRun Run;
    Run.StartTime = 15.f;
    Run.ObserveEyes(true, true);
    Run.ObserveEyes(false, false);
    const FKWAchievements Clean = Run.Results(true, 114.99f, false);
    TestTrue(TEXT("Leaving the flashlight earns its star"), Clean.bNoFlashlight);
    TestTrue(TEXT("Under 100 gameplay seconds earns the clock"), Clean.bUnder100Seconds);
    TestTrue(TEXT("Forced blinks do not count"), Clean.bNoManualBlink);
    const FKWAchievements Late = Run.Results(true, 115.f, true);
    TestFalse(TEXT("Picking up without switching on still counts"), Late.bNoFlashlight);
    TestFalse(TEXT("Exactly 100 seconds misses the clock"), Late.bUnder100Seconds);
    TestTrue(TEXT("The eye is independent"), Late.bNoManualBlink);
    Run.ObserveEyes(true, false);
    Run.ObserveEyes(false, false);
    Run.ObserveEyes(true, true);
    TestFalse(TEXT("One manual blink persists"), Run.Results(true, 120.f, false).bNoManualBlink);
    const FKWAchievements Failed = FKWRun().Results(false, 1.f, false);
    TestFalse(TEXT("No awards without an escape"),
        Failed.bNoFlashlight || Failed.bUnder100Seconds || Failed.bNoManualBlink);
    TestTrue(TEXT("A fresh run clears the blink"), FKWRun().Results(true, 5.f, false).bNoManualBlink);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWAchievementWidgetTest, "KeepWatching.Achievements.Widget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWAchievementWidgetTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    UClass* Class = LoadClass<UKWAchievementWidget>(nullptr,
        TEXT("/Game/KeepWatchingArt/Achievements/WBP_Achievements.WBP_Achievements_C"));
    TestNotNull(TEXT("Achievement Widget Blueprint"), Class);
    if (!Class) return false;
    UKWAchievementWidget* Widget = CreateWidget<UKWAchievementWidget>(World, Class);
    TestNotNull(TEXT("Created widget"), Widget);
    if (!Widget) return false;
    UImage* Stars[] = {
        Cast<UImage>(Widget->GetWidgetFromName(TEXT("FlashlightStar"))),
        Cast<UImage>(Widget->GetWidgetFromName(TEXT("ClockStar"))),
        Cast<UImage>(Widget->GetWidgetFromName(TEXT("EyeStar")))
    };
    for (const UImage* Star : Stars)
    {
        TestNotNull(TEXT("Star image"), Star);
        if (!Star) return false;
        TestNotNull(TEXT("Star texture"), Star->Brush.GetResourceObject());
    }
    for (int32 Mask = 0; Mask < 8; ++Mask)
    {
        Widget->ShowResults({ (Mask & 1) != 0, (Mask & 2) != 0, (Mask & 4) != 0 });
        for (int32 Index = 0; Index < 3; ++Index)
        {
            TestEqual(TEXT("Only earned stars are white"), Stars[Index]->ColorAndOpacity == FLinearColor::White,
                (Mask & (1 << Index)) != 0);
        }
    }
    return true;
}
#endif
