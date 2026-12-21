#include "KWPlayerController.h"
#include "KWFuseInteraction.h"
#include "SKWOverlay.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Math/InterpCurve.h"
#include "Sound/SoundBase.h"

struct FKWOpeningShot
{
    static constexpr float FillCandelas = 7.f;
    FMinimalViewInfo StandingView;
    FInterpCurveVector Positions;
    FInterpCurveVector Angles;
    TWeakObjectPtr<UPointLightComponent> Fill;
    TWeakObjectPtr<UGameViewportClient> ViewportClient;
    TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> HiddenWidgets;
    bool bSavedMotionBlur = true;
    bool bDisabledMotionBlur = false;
    float Time = 0.f;

    FKWOpeningShot(const FMinimalViewInfo& Standing, const FVector& Flashlight, float FloorZ)
        : StandingView(Standing)
    {
        const FVector Forward = (Flashlight - Standing.Location).GetSafeNormal2D();
        const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
        const FVector Base(Standing.Location.X, Standing.Location.Y, FloorZ);
        const float Height = Standing.Location.Z - FloorZ;
        const FVector Start = Base + Forward * 145.f - Right * 24.f + FVector::UpVector * 18.f;
        const FRotator Aim = (Flashlight - Start).Rotation();
        const float Turn = FMath::FindDeltaAngleDegrees(Aim.Yaw, Standing.Rotation.Yaw);

        // Each key is in seconds, centimetres along/across the floor, fraction of
        // standing eye height, then pitch, yaw relative to the flashlight and roll.
        const auto Key = [&](float Seconds, float Along, float Across, float Rise,
                             float Pitch, float Yaw, float Roll)
        {
            const FVector Eye = Base + Forward * Along + Right * Across + FVector::UpVector * (Height * Rise);
            const int32 Index = Positions.AddPoint(Seconds, Eye);
            Angles.AddPoint(Seconds, FVector(Pitch, Aim.Yaw + Yaw, Roll));
            Positions.Points[Index].InterpMode = CIM_CurveAutoClamped;
            Angles.Points[Index].InterpMode = CIM_CurveAutoClamped;
        };

        // Hold on the lamp, roll onto an elbow, then look down while pushing up.
        Key(0.00f, 145.f, -24.f, 18.f / Height, Aim.Pitch,        0.f, -51.f);
        Key(0.55f, 144.f, -24.f, 18.f / Height, Aim.Pitch - 1.f, -1.f, -50.f);
        Key(1.15f, 135.f, -18.f, 0.15f, -11.f, -4.f, -43.f);
        Key(1.62f, 110.f,  -5.f, 0.22f, -43.f, -7.f, -28.f);
        Key(2.05f,  80.f,  11.f, 0.32f, -74.f, Turn * 0.48f, -12.f);
        Key(2.48f,  56.f,  15.f, 0.43f, -81.f, Turn * 0.78f,  -4.f);
        Key(2.86f,  45.f,  10.f, 0.52f, -76.f, Turn, 1.f);
        // The head lifts quickly over the feet and settles back to the live POV.
        Key(3.22f,  34.f,   3.f, 0.70f, -51.f, Turn + 2.f,  2.f);
        Key(3.62f,  13.f,  -3.f, 0.92f, -17.f, Turn + 1.f, -1.f);
        Key(4.03f,  -2.f,  -2.f, 1.01f,   1.f, Turn - 1.f, -0.6f);
        Key(4.42f,   1.f,   1.f, 0.99f,  -1.f, Turn + 0.3f, 0.3f);
        Key(5.06f,   0.f,   0.f, 1.f, Standing.Rotation.Pitch, Turn, Standing.Rotation.Roll);
        Positions.AutoSetTangents(0.f, true);
        Angles.AutoSetTangents(0.f, true);
    }

    void Begin(APlayerController& Player, const FVector& Flashlight)
    {
        // The character adds its camera feed directly to the viewport, outside AHUD.
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Player, Widgets, UUserWidget::StaticClass(), true);
        for (UUserWidget* Widget : Widgets)
        {
            if (Widget->GetOwningPlayer() == &Player)
            {
                HiddenWidgets.Add(Widget, Widget->GetVisibility());
                Widget->SetVisibility(ESlateVisibility::Collapsed);
            }
        }

        // Disable viewport motion blur for the entire start screen and intro cutscene.
        if (ULocalPlayer* Local = Player.GetLocalPlayer())
        {
            if (UGameViewportClient* Viewport = Local->ViewportClient)
            {
                ViewportClient = Viewport;
                bSavedMotionBlur = Viewport->EngineShowFlags.MotionBlur != 0;
                Viewport->EngineShowFlags.SetMotionBlur(false);
                bDisabledMotionBlur = true;
            }
        }

        // A soft pool of reflected light keeps the floor readable during the dip.
        UPointLightComponent* Light = NewObject<UPointLightComponent>(Player.GetPawn());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetCastShadows(false);
        Light->SetWorldLocation(FMath::Lerp(StandingView.Location, Flashlight, 0.55f) + FVector::UpVector * 65.f);
        Light->SetAttenuationRadius(580.f);
        Light->SetSourceRadius(25.f);
        Light->SetSoftSourceRadius(45.f);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetIntensity(FillCandelas);
        Light->SetLightColor(FLinearColor(1.f, 0.90f, 0.58f));
        Light->RegisterComponent();
        Fill = Light;
    }

    bool Advance(float DeltaSeconds)
    {
        // The first core tick can include time spent loading or waiting on the title.
        Time += FMath::Min(DeltaSeconds, 0.1f);
        if (Fill.IsValid())
        {
            Fill->SetIntensity(FillCandelas * (1.f - FMath::SmoothStep(2.85f, 4.55f, Time)));
        }
        return Time < Positions.Points.Last().InVal;
    }

    void Finish()
    {
        if (bDisabledMotionBlur && ViewportClient.IsValid())
        {
            ViewportClient->EngineShowFlags.SetMotionBlur(bSavedMotionBlur);
            bDisabledMotionBlur = false;
        }
        if (Fill.IsValid())
        {
            Fill->DestroyComponent();
        }
        for (const auto& Entry : HiddenWidgets)
        {
            if (Entry.Key.IsValid())
            {
                Entry.Key->SetVisibility(Entry.Value);
            }
        }
    }

    void GetCamera(FMinimalViewInfo& View) const
    {
        View = StandingView;
        View.Location = Positions.Eval(Time);
        const FVector Rotation = Angles.Eval(Time);
        View.Rotation = FRotator(Rotation.X, Rotation.Y, Rotation.Z);
        const float OpeningFOV = FMath::Min(55.f, StandingView.FOV);
        View.FOV = FMath::Lerp(OpeningFOV, StandingView.FOV, FMath::SmoothStep(0.8f, 3.5f, Time));
    }
};

void AKWPlayerController::PrepareOpening()
{
    APawn* PlayerPawn = GetPawn();
    AActor* Ground = Interaction->GetGroundFlashlight();
    if (!PlayerPawn || !Ground || !PlayerCameraManager)
    {
        return;
    }

    // The flashlight asset's pivot is below the floor. Aim at the visible mesh.
    const UStaticMeshComponent* Mesh = Ground->FindComponentByClass<UStaticMeshComponent>();
    PlayerCameraManager->UpdateCamera(0.f);
    const FMinimalViewInfo& Standing = PlayerCameraManager->GetCameraCachePOV();
    FHitResult Floor;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(KWOpeningFloor), true, PlayerPawn);
    if (!Mesh || !GetWorld()->LineTraceSingleByChannel(Floor, Standing.Location,
        Standing.Location - FVector::UpVector * 250.f, ECC_Visibility, Query) ||
        Standing.Location.Z - Floor.ImpactPoint.Z < 60.f)
    {
        return;
    }

    Opening = MakeShared<FKWOpeningShot>(Standing, Mesh->Bounds.Origin, Floor.ImpactPoint.Z);
    Opening->Begin(*this, Mesh->Bounds.Origin);
    PlayerCameraManager->SetGameCameraCutThisFrame();
    PlayerCameraManager->UpdateCamera(0.f);
}

void AKWPlayerController::StartOpening()
{
    SetScreen(EKWScreen::Opening);
    if (OpeningWakeSound)
    {
        if (UAudioComponent* Audio = UGameplayStatics::CreateSound2D(this, OpeningWakeSound))
        {
            Audio->bIsUISound = true;
            Audio->bAutoDestroy = true;
            Audio->Play();
        }
    }
    // As in the grab shot, only the camera advances while the world is paused.
    OpeningTicker = FTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &AKWPlayerController::TickOpening));
}

void AKWPlayerController::FinishOpening()
{
    if (OpeningTicker.IsValid())
    {
        FTicker::GetCoreTicker().RemoveTicker(OpeningTicker);
        OpeningTicker.Reset();
    }
    if (Opening)
    {
        Opening->Finish();
        Opening.Reset();
    }
}

bool AKWPlayerController::TickOpening(float DeltaSeconds)
{
    if (!Opening || !Overlay.IsValid() || Screen != EKWScreen::Opening)
    {
        return false;
    }
    if (!Opening->Advance(DeltaSeconds))
    {
        OpeningTicker.Reset();
        SetScreen(EKWScreen::Playing);
        PlayerCameraManager->UpdateCamera(0.f);
        return false;
    }
    // Clear the menu during the shot's opening hold on the flashlight.
    Overlay->SetRenderOpacity(1.f - FMath::SmoothStep(0.f, 0.32f, Opening->Time));
    PlayerCameraManager->UpdateCamera(0.f);
    return true;
}

bool AKWPlayerController::GetOpeningCamera(FMinimalViewInfo& View) const
{
    if (!Opening)
    {
        return false;
    }
    Opening->GetCamera(View);
    return true;
}
