#include "KWFuseInteraction.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWFuseFrontTest, "KeepWatching.Fuse.FrontOnly",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWFuseFrontTest::RunTest(const FString& Parameters)
{
    const FVector Front(1, 0, 0);
    const auto At = [](float Degrees)
    {
        const float Radians = FMath::DegreesToRadians(Degrees);
        return FVector(FMath::Cos(Radians), FMath::Sin(Radians), 0.f);
    };
    TestTrue(TEXT("Straight in front"), KWFuseView::IsInFront(Front, false, At(0)));
    TestTrue(TEXT("Slightly to one side"), KWFuseView::IsInFront(Front, false, At(40)));
    TestTrue(TEXT("Slightly to the other side"), KWFuseView::IsInFront(Front, false, At(-40)));
    TestFalse(TEXT("From the side"), KWFuseView::IsInFront(Front, false, At(70)));
    TestFalse(TEXT("Square to the side"), KWFuseView::IsInFront(Front, false, At(90)));
    TestFalse(TEXT("From behind"), KWFuseView::IsInFront(Front, false, At(180)));
    TestTrue(TEXT("A free-standing box works from its back face"), KWFuseView::IsInFront(Front, true, At(180)));
    TestFalse(TEXT("A free-standing box still refuses its sides"), KWFuseView::IsInFront(Front, true, At(95)));
    TestTrue(TEXT("Unknown front allows any side"), KWFuseView::IsInFront(FVector::ZeroVector, false, At(180)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWFuseCloseUpTest, "KeepWatching.Fuse.CloseUpFraming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWFuseCloseUpTest::RunTest(const FString& Parameters)
{
    // 90 degree horizontal FOV on a square screen: half extent / distance = tan(45) = 1.
    TestEqual(TEXT("Fills the whole square screen"), KWFuseView::CloseUpDistance(0, 50, 90, 1, 1), 50.f, 0.01f);
    TestEqual(TEXT("Fills half the screen from twice as far"), KWFuseView::CloseUpDistance(50, 50, 90, 1, 0.5f), 100.f, 0.01f);

    // A tall box on a wide screen is limited by the screen height, a wide one by its width.
    const float Tall = KWFuseView::CloseUpDistance(20, 40, 60, 16.f / 9.f, 0.8f);
    const float Wide = KWFuseView::CloseUpDistance(80, 10, 60, 16.f / 9.f, 0.8f);
    TestEqual(TEXT("Tall box framed by height"), Tall, 40.f / (0.8f * FMath::Tan(PI / 6.f) / (16.f / 9.f)), 0.01f);
    TestEqual(TEXT("Wide box framed by width"), Wide, 80.f / (0.8f * FMath::Tan(PI / 6.f)), 0.01f);
    TestTrue(TEXT("Narrower FOV needs more distance"),
        KWFuseView::CloseUpDistance(20, 30, 48, 16.f / 9.f, 0.8f) > KWFuseView::CloseUpDistance(20, 30, 70, 16.f / 9.f, 0.8f));
    return true;
}
#endif
