#include "KWFuseInteraction.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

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
    TestTrue(TEXT("Straight in front"), KWFuseView::CanRepairFrom(Front, At(0), Front));
    TestTrue(TEXT("Slightly to one side"), KWFuseView::CanRepairFrom(Front, At(40), Front));
    TestTrue(TEXT("Slightly to the other side"), KWFuseView::CanRepairFrom(Front, At(-40), At(-45)));
    TestFalse(TEXT("A side approach cannot repair even when aiming at the front"), KWFuseView::CanRepairFrom(Front, At(50), Front));
    TestFalse(TEXT("A side hit cannot repair even from in front"), KWFuseView::CanRepairFrom(Front, At(25), At(90)));
    TestFalse(TEXT("From behind"), KWFuseView::CanRepairFrom(Front, At(180), -Front));
    TestFalse(TEXT("Missing front socket"), KWFuseView::CanRepairFrom(FVector::ZeroVector, At(0), Front));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWFuseMeshInteractionTest, "KeepWatching.Fuse.MeshInteraction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWFuseMeshInteractionTest::RunTest(const FString& Parameters)
{
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/KeepWatchingArt/FuseBox/fusebox.fusebox"));
    TestNotNull(TEXT("School fusebox mesh"), Mesh);
    if (!Mesh)
    {
        return false;
    }

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    APlayerController* Player = World->SpawnActor<APlayerController>();
    ACharacter* Pawn = World->SpawnActor<ACharacter>();
    Player->Possess(Pawn);
    UKWFuseInteraction* Interaction = NewObject<UKWFuseInteraction>(Player);
    Interaction->RegisterComponent();

    const FVector BoxLocation(1000.f, 1000.f, 1000.f);
    AStaticMeshActor* Box = World->SpawnActor<AStaticMeshActor>();
    Box->Tags.Add(TEXT("KW_Objectives"));
    Box->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Box->GetStaticMeshComponent()->SetStaticMesh(Mesh);
    Box->SetActorLocation(BoxLocation);

    FHitResult Back;
    FCollisionQueryParams ComplexTrace(SCENE_QUERY_STAT(KWFuseMeshTest), true);
    TestTrue(TEXT("The rear panel blocks a trace before it reaches the internals"),
        World->LineTraceSingleByChannel(Back, BoxLocation + FVector(0.f, 150.f, 30.f),
            BoxLocation + FVector(0.f, 0.f, 30.f), ECC_Visibility, ComplexTrace) &&
        Back.GetActor() == Box && Back.ImpactNormal.Y > 0.9f);

    const auto Aim = [&](const FVector& Stand, const FVector& Target)
    {
        Pawn->SetActorLocation(BoxLocation + Stand);
        Player->SetControlRotation((BoxLocation + Target - Pawn->GetPawnViewLocation()).Rotation());
        Interaction->Update(*Player, 0.f);
    };

    const FVector FrontPanel(0.f, -32.f, 30.f);
    Aim(FVector(105.f, -75.f, 30.f), FrontPanel);
    TestFalse(TEXT("No prompt while aiming at the panel from the side"), Interaction->HasPrompt());
    Interaction->Press(*Player);
    Interaction->Update(*Player, 5.f);
    TestEqual(TEXT("Holding E from the side does not repair"), Interaction->GetRepairedCount(), 0);
    Interaction->Release();

    Aim(FVector(130.f, -170.f, 30.f), FVector(48.f, 20.f, 30.f));
    FVector Eye;
    FRotator View;
    Player->GetPlayerViewPoint(Eye, View);
    FHitResult Side;
    TestTrue(TEXT("The side-aim test reaches the cabinet's side wall"),
        World->LineTraceSingleByChannel(Side, Eye, Eye + View.Vector() * 250.f, ECC_Visibility, ComplexTrace) &&
        Side.GetActor() == Box && Side.ImpactNormal.X > 0.9f);
    TestFalse(TEXT("No prompt while aiming at the side of the cabinet"), Interaction->HasPrompt());
    Aim(FVector(0.f, 150.f, 30.f), FrontPanel);
    TestFalse(TEXT("No prompt at the closed rear panel"), Interaction->HasPrompt());

    Aim(FVector(80.f, -155.f, 30.f), FrontPanel);
    TestTrue(TEXT("The front panel can be used from a slight angle"), Interaction->HasPrompt());
    Interaction->Press(*Player);
    Interaction->Update(*Player, 5.f);
    TestEqual(TEXT("Holding E in front completes the repair"), Interaction->GetRepairedCount(), 1);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWFlashlightBatteryTest, "KeepWatching.Flashlight.BatteryLife",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWFlashlightBatteryTest::RunTest(const FString& Parameters)
{
    constexpr float Duration = 200.f;
    TestEqual(TEXT("Full battery is 100%"), KWFlashlightBattery::Percent(200.f, Duration), 1.f, 0.0001f);
    TestEqual(TEXT("Half battery is 50%"), KWFlashlightBattery::Percent(100.f, Duration), 0.5f, 0.0001f);
    TestEqual(TEXT("Empty battery is 0%"), KWFlashlightBattery::Percent(0.f, Duration), 0.f, 0.0001f);

    TestEqual(TEXT("Battery does not drain when light is off"),
        KWFlashlightBattery::Drain(200.f, 15.f, false), 200.f, 0.0001f);
    TestEqual(TEXT("Battery drains 1s per second when light is on"),
        KWFlashlightBattery::Drain(200.f, 50.f, true), 150.f, 0.0001f);
    TestEqual(TEXT("Battery clamps at 0 after 200s"),
        KWFlashlightBattery::Drain(10.f, 25.f, true), 0.f, 0.0001f);

    // MappedFillPercent maps [0, 1] onto the visible bar UV span of KW-Flash-03.
    TestEqual(TEXT("0% maps to 0.0 fill"),
        KWFlashlightBattery::MappedFillPercent(0.f, 0.2581f, 0.7988f, true), 0.f, 0.0001f);
    TestEqual(TEXT("100% right-to-left maps to 1 - MinU"),
        KWFlashlightBattery::MappedFillPercent(1.f, 0.2581f, 0.7988f, true), 1.f - 0.2581f, 0.0001f);
    TestEqual(TEXT("100% left-to-right maps to MaxU"),
        KWFlashlightBattery::MappedFillPercent(1.f, 0.2581f, 0.7988f, false), 0.7988f, 0.0001f);
    TestTrue(TEXT("Low positive charge stays inside visible bar region"),
        KWFlashlightBattery::MappedFillPercent(0.05f, 0.2581f, 0.7988f, true) > (1.f - 0.7988f));
    return true;
}
#endif
