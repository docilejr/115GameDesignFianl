#include "KWGhostSight.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Math/PerspectiveMatrix.h"
#include "Misc/AutomationTest.h"
#include "SceneView.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWGhostFrameTest, "KeepWatching.Ghost.ViewportEdges",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWGhostFrameTest::RunTest(const FString& Parameters)
{
    // With identity view rotation, X/Y are horizontal/vertical and Z is depth.
    FSceneViewProjectionData View;
    View.ViewOrigin = FVector::ZeroVector;
    View.ViewRotationMatrix = FMatrix::Identity;
    View.ProjectionMatrix = FReversedZPerspectiveMatrix(PI / 4.f, 1600.f, 900.f, 10.f);

    const auto Visible = [&View](float X, float Y, float Z, const FVector& Extent)
    {
        return KWGhostView::IntersectsFrame(View, FBox::BuildAABB(FVector(X, Y, Z), Extent));
    };
    const FVector Body(12.f, 10.f, 1.f);
    TestTrue(TEXT("Centered"), Visible(0, 0, 100, Body));
    TestTrue(TEXT("Right edge, center outside"), Visible(108, 0, 100, Body));
    TestTrue(TEXT("Left edge, center outside"), Visible(-108, 0, 100, Body));
    TestTrue(TEXT("Top edge, center outside"), Visible(0, 63, 100, Body));
    TestTrue(TEXT("Bottom edge, center outside"), Visible(0, -63, 100, Body));
    TestTrue(TEXT("Only a corner remains"), Visible(110, 64, 100, Body));
    TestTrue(TEXT("Frame crosses a box with all eight corners outside"), Visible(0, 0, 100, FVector(150, 100, 1)));
    TestFalse(TEXT("Fully past the right edge"), Visible(116, 0, 100, Body));
    TestFalse(TEXT("Fully past the top edge"), Visible(0, 70, 100, Body));
    TestFalse(TEXT("Behind the player"), Visible(0, 0, -100, Body));
    TestFalse(TEXT("Inside the near clip"), Visible(0, 0, 4, FVector(1.f)));

    View.ProjectionMatrix = FReversedZPerspectiveMatrix(PI / 4.f, 1000.f, 1000.f, 10.f);
    TestTrue(TEXT("Square viewport includes the same upper box"), Visible(0, 70, 100, Body));
    View.ProjectionMatrix = FReversedZPerspectiveMatrix(PI / 6.f, 1600.f, 900.f, 10.f);
    TestFalse(TEXT("Narrower FOV excludes the right edge box"), Visible(108, 0, 100, Body));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWGhostReleaseTest, "KeepWatching.Ghost.ContinuousAbsence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWGhostReleaseTest::RunTest(const FString& Parameters)
{
    KWGhostView::FObservation Sight;
    TestTrue(TEXT("A visible ghost is held"), Sight.Update(true, 0.016f));
    TestTrue(TEXT("A single missed sample cannot start a chase"), Sight.Update(false, 0.07f));
    TestTrue(TEXT("An edge reappearing resets the timer"), Sight.Update(true, 0.016f));
    TestTrue(TEXT("Short second absence stays held"), Sight.Update(false, 0.12f));
    TestFalse(TEXT("Continuous full absence allows chasing"), Sight.Update(false, 0.04f));
    TestTrue(TEXT("Reacquiring any visible part stops immediately"), Sight.Update(true, 0.001f));
    return true;
}
#endif
