#include "KWFuseInteraction.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWFuseStandZoneTest, "KeepWatching.Fuse.StandZone",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWFuseStandZoneTest::RunTest(const FString& Parameters)
{
    // A box 20 deep centered at the origin, front face toward +X: the square spans X 35..105, Y -40..40.
    const KWFuseZone::FStandZone Zone = KWFuseZone::MakeZone(FVector::ZeroVector, FVector(1.f, 0.f, 0.f), 10.f);
    TestTrue(TEXT("Standing in the middle of the square"), Zone.Contains(FVector(70.f, 0.f, 0.f)));
    TestTrue(TEXT("Near edge of the square"), Zone.Contains(FVector(36.f, 39.f, 0.f)));
    TestTrue(TEXT("Player capsule is higher than the box center"), Zone.Contains(FVector(70.f, 0.f, 90.f)));
    TestFalse(TEXT("Pressed against the box"), Zone.Contains(FVector(20.f, 0.f, 0.f)));
    TestFalse(TEXT("Too far back"), Zone.Contains(FVector(130.f, 0.f, 0.f)));
    TestFalse(TEXT("Off to the side"), Zone.Contains(FVector(70.f, 60.f, 0.f)));
    TestFalse(TEXT("Behind the box"), Zone.Contains(FVector(-70.f, 0.f, 0.f)));
    TestFalse(TEXT("A floor above"), Zone.Contains(FVector(70.f, 0.f, 400.f)));

    // A tilted front direction is flattened to the floor plane.
    const KWFuseZone::FStandZone Tilted = KWFuseZone::MakeZone(FVector::ZeroVector, FVector(0.f, -1.f, 0.5f), 10.f);
    TestTrue(TEXT("Front toward -Y"), Tilted.Contains(FVector(0.f, -70.f, 0.f)));
    TestFalse(TEXT("Not toward +Y"), Tilted.Contains(FVector(0.f, 70.f, 0.f)));
    return true;
}
#endif
