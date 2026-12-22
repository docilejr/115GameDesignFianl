#include "KWLightingOutage.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKWLightingOutageTest, "KeepWatching.Lighting.OutagePreservesFusePower",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKWLightingOutageTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };

    const auto SpawnLight = [World](float Intensity)
    {
        APointLight* Actor = World->SpawnActor<APointLight>();
        ULightComponent* Light = Actor->GetLightComponent();
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensity(Intensity);
        return Light;
    };
    ULightComponent* CeilingLight = SpawnLight(10.f);
    CeilingLight->GetOwner()->Tags.Add(TEXT("KW_Lights"));
    ULightComponent* BounceLight = SpawnLight(4.f);
    BounceLight->GetOwner()->Tags.Add(TEXT("KW_OutageFill"));
    ULightComponent* Flashlight = SpawnLight(7.f);

    UStaticMeshComponent* Fixture = World->SpawnActor<AStaticMeshActor>()->GetStaticMeshComponent();
    Fixture->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
    Fixture->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/KeepWatchingGreybox/Materials/M_KW_Light.M_KW_Light")));

    AActor* Owner = World->SpawnActor<AActor>();
    UClass* ManagerClass = LoadClass<UKWLightingOutage>(nullptr,
        TEXT("/Game/FirstPersonBP/Blueprints/BP_LightingManager.BP_LightingManager_C"));
    TestNotNull(TEXT("Lighting manager Blueprint"), ManagerClass);
    if (!ManagerClass)
    {
        return false;
    }
    UKWLightingOutage* Outage = NewObject<UKWLightingOutage>(Owner, ManagerClass);
    Outage->RegisterComponent();
    Owner->DispatchBeginPlay();

    int32 Moves = 0;
    Outage->BeginFlicker(0.1f, FSimpleDelegate::CreateLambda([&]()
    {
        TestFalse(TEXT("Relocation precedes restoration"), CeilingLight->IsVisible());
        ++Moves;
    }));
    for (int32 Frame = 0; Frame < 5; ++Frame)
    {
        Outage->Update(1.f / 60.f);
    }
    TestFalse(TEXT("Fixture lights and fill stay dark"), CeilingLight->IsVisible() || BounceLight->IsVisible());
    TestEqual(TEXT("No early teleport"), Moves, 0);
    Outage->Update(1.f / 60.f);
    TestTrue(TEXT("Both lights return after 0.1 seconds"), CeilingLight->IsVisible() && BounceLight->IsVisible());
    TestEqual(TEXT("Teleport once"), Moves, 1);

    constexpr float Step = 1.f / 32.f;
    float Elapsed = 0.f;
    while (CeilingLight->Intensity == 10.f && Elapsed < 40.f)
    {
        Outage->Update(Step);
        Elapsed += Step;
    }
    const float SurgeStart = Elapsed;
    TestTrue(TEXT("The light surges within half a second of the allowed cutoff window"),
        SurgeStart >= 19.5f && SurgeStart < 40.f && CeilingLight->Intensity > 10.f);
    UMaterialInstanceDynamic* Glow = Cast<UMaterialInstanceDynamic>(Fixture->GetMaterial(0));
    TestNotNull(TEXT("Fixture glow responds to the outage"), Glow);
    if (!Glow)
    {
        return false;
    }
    const FName IntensityParameter(TEXT("Intensity"));
    TestTrue(TEXT("Fixture glow surges too"), Glow->K2_GetScalarParameterValue(IntensityParameter) > 20.f);

    const float SurgeIntensity = CeilingLight->Intensity;
    Outage->TriggerFlicker();
    TestFalse(TEXT("Flicker masks a surge"), CeilingLight->IsVisible());
    Outage->Update(0.1f);
    TestEqual(TEXT("The Blueprint resumes the same surge"), CeilingLight->Intensity, SurgeIntensity);

    CeilingLight->SetIntensity(30.f);
    while (CeilingLight->IsVisible() && Elapsed < 41.f)
    {
        Outage->Update(Step);
        Elapsed += Step;
    }
    TestTrue(TEXT("The cutoff falls between 20 and 40 seconds"), Elapsed >= 20.f && Elapsed <= 40.f);
    TestTrue(TEXT("The surge lasts about half a second"), FMath::IsNearlyEqual(Elapsed - SurgeStart, 0.5f, Step));
    TestFalse(TEXT("The ceiling light switches off"), CeilingLight->IsVisible());
    TestFalse(TEXT("The bounce light switches off with the ceiling light"), BounceLight->IsVisible());
    TestEqual(TEXT("The fixture stops glowing"), Glow->K2_GetScalarParameterValue(IntensityParameter), 0.f);
    TestTrue(TEXT("The flashlight stays lit"), Flashlight->IsVisible() && Flashlight->Intensity == 7.f);
    TestEqual(TEXT("Fuse brightness applied during the surge is preserved"), CeilingLight->Intensity, 30.f);

    CeilingLight->SetIntensity(50.f);
    Outage->BeginFlicker(0.1f, FSimpleDelegate());
    Outage->Update(0.1f);
    TestFalse(TEXT("A flicker cannot end the long outage"), CeilingLight->IsVisible());
    Outage->Update(15.f - Step);
    TestFalse(TEXT("The ceiling light stays off through the blackout"), CeilingLight->IsVisible());
    Outage->Update(Step);
    TestTrue(TEXT("The ceiling light switches back on at 15 seconds"), CeilingLight->IsVisible());
    TestTrue(TEXT("The bounce light returns at its normal intensity"),
        BounceLight->IsVisible() && BounceLight->Intensity == 4.f);
    TestEqual(TEXT("Fuse brightness applied in the dark returns immediately"), CeilingLight->Intensity, 50.f);
    TestEqual(TEXT("The fixture returns to normal glow"), Glow->K2_GetScalarParameterValue(IntensityParameter), 20.f);

    Outage->Update(19.f);
    TestTrue(TEXT("Restoration starts a new lit interval"), CeilingLight->IsVisible() && CeilingLight->Intensity == 50.f);
    Outage->Update(22.f);
    TestFalse(TEXT("The lights go out again in the next cycle"), CeilingLight->IsVisible());
    Outage->Update(15.f);
    Outage->TriggerOutage();
    Outage->Update(0.25f);
    TestTrue(TEXT("Manual trigger uses the same surge"), FMath::IsNearlyEqual(CeilingLight->Intensity, 100.f));
    Outage->Update(0.25f);
    TestTrue(TEXT("Manual trigger cuts power"), Outage->IsDark());
    Outage->Update(15.f);
    TestTrue(TEXT("Manual outage also restores"), !Outage->IsDark() && CeilingLight->IsVisible());
    return true;
}
#endif
