#include "KWLightingOutage.h"

#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Light.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FName SchoolLightTag(TEXT("KW_Lights"));
    const FName SchoolLightFillTag(TEXT("KW_OutageFill"));
    const FName FixtureIntensityParameter(TEXT("Intensity"));
    constexpr float MinLitSeconds = 20.f;
    constexpr float MaxLitSeconds = 40.f;
    constexpr float SurgeSeconds = 0.5f;
    constexpr float DarkSeconds = 15.f;
    constexpr float PeakMultiplier = 3.f;
}

UKWLightingOutage::UKWLightingOutage()
{
    static ConstructorHelpers::FObjectFinder<USoundBase> Outage(
        TEXT("/Game/KeepWatchingArt/Audio/outage.outage"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Restore(
        TEXT("/Game/KeepWatchingArt/Audio/on.on"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fixture(
        TEXT("/Game/KeepWatchingGreybox/Materials/M_KW_Light.M_KW_Light"));
    OutageSound = Outage.Object;
    RestoreSound = Restore.Object;
    FixtureMaterial = Fixture.Object;
}

void UKWLightingOutage::BeginPlay()
{
    Super::BeginPlay();
    ScheduleOutage();
}

void UKWLightingOutage::EndPlay(const EEndPlayReason::Type Reason)
{
    RestoreLighting();
    Super::EndPlay(Reason);
}

void UKWLightingOutage::ScheduleOutage()
{
    Phase = EPhase::Lit;
    SecondsRemaining = FMath::FRandRange(MinLitSeconds, MaxLitSeconds);
}

void UKWLightingOutage::Update(float DeltaSeconds)
{
    SecondsRemaining -= DeltaSeconds;

    if (Phase == EPhase::Lit && SecondsRemaining <= SurgeSeconds && !BeginSurge())
    {
        ScheduleOutage();
        return;
    }

    if (Phase == EPhase::Surging)
    {
        if (SecondsRemaining > 0.f)
        {
            const float Alpha = 1.f - SecondsRemaining / SurgeSeconds;
            SetSurgeMultiplier(FMath::Lerp(1.f, PeakMultiplier, Alpha));
            return;
        }

        // Remove the surge before hiding the lights. The level Blueprint can keep
        // setting their normal intensity during the blackout.
        SetSurgeMultiplier(1.f);
        for (const FLightState& Entry : Lights)
        {
            if (ULightComponent* Light = Entry.Component.Get())
            {
                Light->SetVisibility(false);
            }
        }
        if (FixtureGlow)
        {
            FixtureGlow->SetScalarParameterValue(FixtureIntensityParameter, 0.f);
        }
        UGameplayStatics::PlaySound2D(this, OutageSound);
        Phase = EPhase::Dark;
        SecondsRemaining = DarkSeconds;
    }
    else if (Phase == EPhase::Dark && SecondsRemaining <= 0.f)
    {
        RestoreLighting();
        UGameplayStatics::PlaySound2D(this, RestoreSound);
        ScheduleOutage();
    }
}

bool UKWLightingOutage::BeginSurge()
{
    UWorld* World = GetWorld();
    for (TActorIterator<ALight> It(World); It; ++It)
    {
        if (!It->ActorHasTag(SchoolLightTag) && !It->ActorHasTag(SchoolLightFillTag))
        {
            continue;
        }
        ULightComponent* Light = It->GetLightComponent();
        if (Light && Light->Mobility != EComponentMobility::Static && Light->IsVisible())
        {
            Lights.Add({Light, Light->Intensity, Light->Intensity});
        }
    }
    if (Lights.Num() == 0)
    {
        return false;
    }

    if (FixtureMaterial && !FixtureGlow)
    {
        FixtureGlow = UMaterialInstanceDynamic::Create(FixtureMaterial, this);
        NormalFixtureGlow = FixtureGlow->K2_GetScalarParameterValue(FixtureIntensityParameter);
        for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
        {
            UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
            for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
            {
                if (Mesh->GetMaterial(Slot) == FixtureMaterial)
                {
                    Mesh->SetMaterial(Slot, FixtureGlow);
                }
            }
        }
    }

    Phase = EPhase::Surging;
    return true;
}

void UKWLightingOutage::SetSurgeMultiplier(float Multiplier)
{
    for (FLightState& Entry : Lights)
    {
        if (ULightComponent* Light = Entry.Component.Get())
        {
            if (Light->Intensity != Entry.LastAppliedIntensity)
            {
                // A fuse repair can change a light's normal brightness during the surge.
                Entry.NormalIntensity = Light->Intensity;
            }
            Entry.LastAppliedIntensity = Entry.NormalIntensity * Multiplier;
            Light->SetIntensity(Entry.LastAppliedIntensity);
        }
    }
    if (FixtureGlow)
    {
        FixtureGlow->SetScalarParameterValue(FixtureIntensityParameter, NormalFixtureGlow * Multiplier);
    }
}

void UKWLightingOutage::RestoreLighting()
{
    if (Phase == EPhase::Surging)
    {
        SetSurgeMultiplier(1.f);
    }
    else if (Phase == EPhase::Dark)
    {
        for (const FLightState& Entry : Lights)
        {
            if (ULightComponent* Light = Entry.Component.Get())
            {
                Light->SetVisibility(true);
            }
        }
        if (FixtureGlow)
        {
            FixtureGlow->SetScalarParameterValue(FixtureIntensityParameter, NormalFixtureGlow);
        }
    }
    Lights.Reset();
}
