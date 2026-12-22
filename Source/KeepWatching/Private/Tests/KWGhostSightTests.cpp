#include "KWGhostSight.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "KWFuseInteraction.h"
#include "KWLightingOutage.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Math/PerspectiveMatrix.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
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
    TestFalse(TEXT("Blackout releases a watched ghost immediately without a beam"), Sight.Update(false, 0.001f, true));
    TestTrue(TEXT("Beam contact stops her immediately"), Sight.Update(true, 0.001f, true));
    TestFalse(TEXT("Losing the beam resumes pursuit immediately"), Sight.Update(false, 0.001f, true));
    TestTrue(TEXT("Normal observation resumes when the lights return"), Sight.Update(true, 0.001f));
    TestTrue(TEXT("Normal release delay is restored"), Sight.Update(false, 0.07f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWGhostStareTest, "KeepWatching.Ghost.ContinuousStare",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWGhostStareTest::RunTest(const FString& Parameters)
{
    KWGhostView::FStare Stare;
    TestFalse(TEXT("Below threshold"), Stare.Update(true, 4.9f, 5.f));
    TestFalse(TEXT("One frame without sight resets the stare"), Stare.Update(false, 0.01f, 5.f));
    for (int32 Frame = 0; Frame < 300; ++Frame)
    {
        TestFalse(TEXT("Through five new seconds is safe"), Stare.Update(true, 1.f / 60.f, 5.f));
    }
    TestTrue(TEXT("Exceeding five seconds triggers"), Stare.Update(true, 0.01f, 5.f));
    TestFalse(TEXT("No repeated trigger next frame"), Stare.Update(true, 0.01f, 5.f));
    TestTrue(TEXT("Another full stare can trigger again"), Stare.Update(true, 5.f, 5.f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWGhostBeamTest, "KeepWatching.Ghost.BlackoutBeam",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWGhostBeamTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/KeepWatchingArt/Ghost/Ghost_Motion__2_.Ghost_Motion__2_"));
    TestNotNull(TEXT("Ghost mesh"), Asset);
    if (!Asset)
    {
        return false;
    }
    USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(World->SpawnActor<AActor>());
    Mesh->SetSkeletalMesh(Asset);
    Mesh->RegisterComponent();
    Mesh->RefreshBoneTransforms();
    USpotLightComponent* Beam = NewObject<USpotLightComponent>(World->SpawnActor<AActor>());
    Beam->SetMobility(EComponentMobility::Movable);
    Beam->RegisterComponent();
    Beam->SetAttenuationRadius(1000.f);
    Beam->SetOuterConeAngle(0.5f);
    const FVector Origin = Mesh->Bounds.Origin - FVector(500.f, 0.f, 0.f);
    Beam->SetWorldLocation(Origin);
    for (const FName Bone : { FName("Head"), FName("LeftHand"), FName("RightFoot") })
    {
        const int32 Index = Mesh->GetBoneIndex(Bone);
        TestTrue(TEXT("Ghost body part exists"), Index != INDEX_NONE);
        if (Index == INDEX_NONE)
        {
            return false;
        }
        Beam->SetWorldRotation((Mesh->GetBoneTransform(Index).GetLocation() - Origin).Rotation());
        TestTrue(*FString::Printf(TEXT("Narrow beam reaches %s"), *Bone.ToString()),
            KWGhostView::IsIlluminated(*Mesh, *Beam));
    }

    Beam->SetWorldRotation(FRotator(0.f, 180.f, 0.f));
    TestFalse(TEXT("Beam faces away"), KWGhostView::IsIlluminated(*Mesh, *Beam));
    Beam->SetWorldRotation(FRotator::ZeroRotator);
    Beam->SetOuterConeAngle(40.f);
    Beam->SetAttenuationRadius(100.f);
    TestFalse(TEXT("Outside flashlight range"), KWGhostView::IsIlluminated(*Mesh, *Beam));
    Beam->SetAttenuationRadius(1000.f);
    TestTrue(TEXT("Body in range"), KWGhostView::IsIlluminated(*Mesh, *Beam));

    UBoxComponent* Wall = NewObject<UBoxComponent>(World->SpawnActor<AActor>());
    Wall->SetBoxExtent(FVector(10.f, 300.f, 300.f));
    Wall->SetWorldLocation(Origin + FVector(250.f, 0.f, 0.f));
    Wall->SetCollisionProfileName(TEXT("BlockAll"));
    Wall->RegisterComponent();
    TestFalse(TEXT("Walls block the flashlight"), KWGhostView::IsIlluminated(*Mesh, *Beam));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWGroundBeamTest, "KeepWatching.Ghost.GroundFlashlight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWGroundBeamTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    APlayerController* Player = World->SpawnActor<APlayerController>();
    ACharacter* Pawn = World->SpawnActor<ACharacter>();
    Player->SetPawn(Pawn);
    UCameraComponent* Camera = NewObject<UCameraComponent>(Pawn);
    Camera->SetupAttachment(Pawn->GetRootComponent());
    Camera->RegisterComponent();
    UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMeshComponent* Held = NewObject<UStaticMeshComponent>(Pawn);
    Held->SetupAttachment(Camera);
    Held->SetStaticMesh(Model);
    Held->RegisterComponent();
    USpotLightComponent* HandBeam = NewObject<USpotLightComponent>(Pawn);
    HandBeam->SetupAttachment(Camera);
    HandBeam->RegisterComponent();

    FVector Eye;
    FRotator View;
    Player->GetPlayerViewPoint(Eye, View);
    AStaticMeshActor* Pickup = World->SpawnActor<AStaticMeshActor>();
    Pickup->Tags.Add(TEXT("KW_FlashlightPickup"));
    Pickup->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Pickup->GetStaticMeshComponent()->SetStaticMesh(Model);
    Pickup->SetActorLocation(Eye + View.Vector() * 150.f);
    ASpotLight* Ground = World->SpawnActor<ASpotLight>();
    Ground->SpotLightComponent->SetMobility(EComponentMobility::Movable);
    Ground->AttachToActor(Pickup, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

    UKWFuseInteraction* Interaction = NewObject<UKWFuseInteraction>(Player);
    Interaction->RegisterComponent();
    Interaction->InitializeFlashlight(*Pawn);
    UClass* ManagerClass = LoadClass<UKWLightingOutage>(nullptr,
        TEXT("/Game/FirstPersonBP/Blueprints/BP_LightingManager.BP_LightingManager_C"));
    TestNotNull(TEXT("Lighting manager Blueprint"), ManagerClass);
    if (!ManagerClass)
    {
        return false;
    }
    UKWLightingOutage* Lighting = NewObject<UKWLightingOutage>(Player, ManagerClass);
    Lighting->RegisterComponent();
    Lighting->BeginFlicker(0.1f, FSimpleDelegate());
    TestNull(TEXT("The pickup beam goes dark"), Interaction->GetActiveFlashlight());
    Lighting->Update(0.1f);
    TestTrue(TEXT("The pickup beam is available to ghost sight"),
        Interaction->GetActiveFlashlight() == Ground->SpotLightComponent);
    TestFalse(TEXT("The player's flashlight is still off"), Interaction->IsFlashlightOn());
    Ground->SpotLightComponent->SetVisibility(false);
    TestNull(TEXT("A disabled ground beam cannot freeze"), Interaction->GetActiveFlashlight());
    Ground->SpotLightComponent->SetVisibility(true);
    Ground->SetActorHiddenInGame(true);
    TestNull(TEXT("A hidden ground beam cannot freeze"), Interaction->GetActiveFlashlight());
    Ground->SetActorHiddenInGame(false);

    Interaction->Press(*Player);
    TestTrue(TEXT("Flashlight picked up"), Interaction->IsFlashlightPickedUp());
    TestNull(TEXT("Picking up ends the ground beam"), Interaction->GetActiveFlashlight());
    Lighting->BeginFlicker(0.1f, FSimpleDelegate());
    Lighting->Update(0.1f);
    TestNull(TEXT("A switched-off flashlight stays off"), Interaction->GetActiveFlashlight());
    HandBeam->SetVisibility(true);
    Lighting->BeginFlicker(0.1f, FSimpleDelegate());
    TestNull(TEXT("The held beam goes dark"), Interaction->GetActiveFlashlight());
    Interaction->Update(*Player, 0.1f);
    TestEqual(TEXT("The masked beam uses no battery"), Interaction->GetFlashlightBatteryRemaining(),
        Interaction->GetFlashlightBatteryDuration());
    Lighting->Update(0.1f);
    TestTrue(TEXT("Only the handheld beam works after pickup"), Interaction->GetActiveFlashlight() == HandBeam);
    Interaction->Update(*Player, Interaction->GetFlashlightBatteryDuration());
    Lighting->BeginFlicker(0.1f, FSimpleDelegate());
    Lighting->Update(0.1f);
    TestTrue(TEXT("An empty flashlight stays hidden"), HandBeam->bHiddenInGame);
    TestNull(TEXT("An empty battery does not reactivate the ground beam"), Interaction->GetActiveFlashlight());
    return true;
}
#endif
