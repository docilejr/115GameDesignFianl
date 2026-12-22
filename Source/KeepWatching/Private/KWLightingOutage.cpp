#include "KWLightingOutage.h"
#include "KWFuseInteraction.h"

#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Light.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FName SchoolLightTag(TEXT("KW_Lights"));
    const FName SchoolLightFillTag(TEXT("KW_OutageFill"));
    const FName FixtureIntensityParameter(TEXT("Intensity"));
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
    PlanNextOutage();
}

void UKWLightingOutage::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsFlickering())
    {
        OnFlickerEnding.Unbind();
        FlickerRemaining = 0.f;
        SetFlashlightSuppressed(false);
        SetLightsVisible(true);
    }
    RestoreLighting();
    Super::EndPlay(Reason);
}

void UKWLightingOutage::ScheduleOutage(float LitSeconds)
{
    SecondsRemaining = FMath::Max(SurgeSeconds, LitSeconds);
}

void UKWLightingOutage::TriggerOutage()
{
    if (Phase == EPhase::Lit && !IsFlickering())
    {
        ScheduleOutage(SurgeSeconds);
    }
}

void UKWLightingOutage::TriggerFlicker(float Duration)
{
    BeginFlicker(Duration, FSimpleDelegate());
}

void UKWLightingOutage::BeginFlicker(float Duration, FSimpleDelegate BeforeRestore)
{
    if (IsFlickering() || Duration <= 0.f)
    {
        return;
    }
    if (Phase == EPhase::Lit)
    {
        CollectLights();
    }
    FlickerRemaining = Duration;
    OnFlickerEnding = MoveTemp(BeforeRestore);
    FlickerStarted();
}

void UKWLightingOutage::SetFlashlightSuppressed(bool bSuppressed)
{
    if (UKWFuseInteraction* Interaction = GetOwner()->FindComponentByClass<UKWFuseInteraction>())
    {
        Interaction->SetFlashlightSuppressed(bSuppressed);
    }
}

void UKWLightingOutage::ResumeFixtures()
{
    if (Phase != EPhase::Dark)
    {
        SetLightsVisible(true);
        if (Phase == EPhase::Surging)
        {
            SurgeProgress(1.f - SecondsRemaining / SurgeSeconds);
        }
        else
        {
            Lights.Reset();
        }
    }
}

void UKWLightingOutage::Update(float DeltaSeconds)
{
    // Suspend the regular cycle, including a surge or blackout already in progress.
    if (IsFlickering())
    {
        // Avoid a seventh dark frame at 60 Hz due to float subtraction.
        if (DeltaSeconds + SMALL_NUMBER >= FlickerRemaining)
        {
            OnFlickerEnding.ExecuteIfBound();
            OnFlickerEnding.Unbind();
            FlickerRemaining = 0.f;
            FlickerEnded();
        }
        else
        {
            FlickerRemaining -= DeltaSeconds;
        }
        return;
    }
    SecondsRemaining -= DeltaSeconds;

    if (Phase == EPhase::Lit && SecondsRemaining <= SurgeSeconds)
    {
        if (!CollectLights())
        {
            PlanNextOutage();
            return;
        }
        Phase = EPhase::Surging;
    }

    if (Phase == EPhase::Surging)
    {
        if (SecondsRemaining > 0.f)
        {
            SurgeProgress(1.f - SecondsRemaining / SurgeSeconds);
            return;
        }

        BlackoutDue();
    }
    else if (Phase == EPhase::Dark && SecondsRemaining <= 0.f)
    {
        RestorationDue();
    }
}

void UKWLightingOutage::CutPower(float Duration)
{
    // The level Blueprint can keep setting fuse brightness during the blackout.
    SetSurgeMultiplier(1.f);
    SetLightsVisible(false);
    Phase = EPhase::Dark;
    SecondsRemaining = Duration;
}

bool UKWLightingOutage::CollectLights()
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

    return true;
}

void UKWLightingOutage::SetLightsVisible(bool bVisible)
{
    for (const FLightState& Entry : Lights)
    {
        if (ULightComponent* Light = Entry.Component.Get())
        {
            Light->SetVisibility(bVisible);
        }
    }
    if (FixtureGlow)
    {
        FixtureGlow->SetScalarParameterValue(FixtureIntensityParameter, bVisible ? NormalFixtureGlow : 0.f);
    }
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
        SetLightsVisible(true);
    }
    Lights.Reset();
    Phase = EPhase::Lit;
}
