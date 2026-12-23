#include "KWPlayerController.h"
#include "Containers/Ticker.h"
#include "KWMenuWidget.h"
#include "KWFlashlightWidget.h"
#include "KWFuseInteraction.h"
#include "KWGameInstance.h"
#include "KWGhostSight.h"
#include "KWHorrorCameraManager.h"
#include "KWLightingOutage.h"
#include "KWTitleWidget.h"
#include "SKWOverlay.h"
#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/AmbientSound.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundCue.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

AKWPlayerController::AKWPlayerController()
{
    PlayerCameraManagerClass = AKWHorrorCameraManager::StaticClass();
    Interaction = CreateDefaultSubobject<UKWFuseInteraction>(TEXT("FuseInteraction"));
    LightingManagerClass = FSoftClassPath(TEXT("/Game/FirstPersonBP/Blueprints/BP_LightingManager.BP_LightingManager_C"));
    static ConstructorHelpers::FClassFinder<ACharacter> Ghost(TEXT("/Game/GhostAI/BP_GhostCharacter"));
    GhostClass = Ghost.Class;
    GhostSightClass = FSoftClassPath(TEXT("/Game/GhostAI/BP_GhostStare.BP_GhostStare_C"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> CatchSequence(
        TEXT("/Game/KeepWatchingArt/Ghost/Ghost_Catch_V2.Ghost_Catch_V2"));
    GhostCatchSequence = CatchSequence.Object;
    static ConstructorHelpers::FObjectFinder<USoundCue> CatchCue(
        TEXT("/Game/KeepWatchingArt/Audio/KW-laugh_Cue.KW-laugh_Cue"));
    GhostCatchCue = CatchCue.Object;
    static ConstructorHelpers::FObjectFinder<USoundBase> WakeSound(
        TEXT("/Game/KeepWatchingArt/Audio/KW-wake.KW-wake"));
    OpeningWakeSound = WakeSound.Object;
    TitleWidgetClass = FSoftClassPath(TEXT("/Game/KeepWatchingArt/titles/WBP_TitleScreen.WBP_TitleScreen_C"));
    static ConstructorHelpers::FObjectFinder<UFont> SettingsFont(
        TEXT("/Game/Slate/Fonts/ChironSungHK-Medium_Font.ChironSungHK-Medium_Font"));
    TitleSettingsFont = SettingsFont.Object;
    FlashlightWidgetClass = FSoftClassPath(TEXT("/Game/KeepWatchingArt/Flashlight/WBP_FlashlightHUD.WBP_FlashlightHUD_C"));
    PauseWidgetClass = FSoftClassPath(TEXT("/Game/KeepWatchingArt/Menus/WBP_PauseScreen.WBP_PauseScreen_C"));
    CaughtWidgetClass = FSoftClassPath(TEXT("/Game/KeepWatchingArt/Menus/WBP_CaughtScreen.WBP_CaughtScreen_C"));
    EscapeWidgetClass = FSoftClassPath(TEXT("/Game/KeepWatchingArt/Menus/WBP_EscapeScreen.WBP_EscapeScreen_C"));
}

void AKWPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindAction("KWPause", IE_Pressed, this, &AKWPlayerController::TogglePauseMenu).bExecuteWhenPaused = true;
    // A pawn with the repair Blueprint must still receive its raw E press and release.
    InputComponent->BindAction("KWInteract", IE_Pressed, this, &AKWPlayerController::BeginInteract).bConsumeInput = false;
    InputComponent->BindAction("KWInteract", IE_Released, this, &AKWPlayerController::EndInteract).bConsumeInput = false;
}

void AKWPlayerController::SetPawn(APawn* InPawn)
{
    const bool bPawnChanged = GetPawn() != InPawn;
    Super::SetPawn(InPawn);
    if (bPawnChanged && InPawn)
    {
        Interaction->InitializeFlashlight(*InPawn);
        // FirstPersonCharacter distinguishes accepted manual closes from fatigue blinks.
        EyesClosed = FindField<UBoolProperty>(InPawn->GetClass(), TEXT("EyesClosed"));
        ForcedBlink = FindField<UBoolProperty>(InPawn->GetClass(), TEXT("Forced"));
    }
}

void AKWPlayerController::TryInitialize()
{
    ULocalPlayer* Local = GetLocalPlayer();
    if (Overlay.IsValid() || !Local || !Local->ViewportClient || !Local->ViewportClient->Viewport)
    {
        return;
    }

    UKWGameInstance* Game = GetGameInstance<UKWGameInstance>();
    if (!ensure(Game))
    {
        return;
    }

    // One manager per local game. Register it before any ghost can request a flicker.
    UClass* ManagerClass = LightingManagerClass.LoadSynchronous();
    if (ensure(ManagerClass))
    {
        LightingManager = NewObject<UKWLightingOutage>(this, ManagerClass);
        LightingManager->RegisterComponent();
    }

    SpawnHandle = GetWorld()->AddOnActorSpawnedHandler(
        FOnActorSpawned::FDelegate::CreateUObject(this, &AKWPlayerController::RegisterGhost));
    for (TActorIterator<ACharacter> It(GetWorld(), GhostClass); It; ++It)
    {
        RegisterGhost(*It);
    }

    SAssignNew(Overlay, SKWOverlay).Owner(this);
    Local->ViewportClient->AddViewportWidgetContent(Overlay.ToSharedRef(), 100);
    Game->ApplyVolume(GetWorld());
    // Keep level ambience running while the title screen and opening cutscene pause the world.
    for (TActorIterator<AAmbientSound> It(GetWorld()); It; ++It)
    {
        if (UAudioComponent* Audio = It->GetAudioComponent())
        {
            Audio->SetUISound(true);
            Audio->bAllowSpatialization = false;
            if (Audio->IsPlaying())
            {
                Audio->Stop();
            }
            Audio->Play();
        }
    }
    const bool bPreview = !Game->bRestarting && FParse::Param(FCommandLine::Get(), TEXT("KWPreviewGrab"));
    PreviewCountdown = bPreview ? 1.25f : -1.f;
    if (Game->bRestarting || bPreview)
    {
        SetScreen(EKWScreen::Playing);
    }
    else
    {
        PrepareOpening();
        SetScreen(EKWScreen::Title);
    }
    Game->bRestarting = false;
}

void AKWPlayerController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    if (!Overlay.IsValid())
    {
        // The first player tick has a viewport, a possessed pawn and its Blueprint HUD.
        TryInitialize();
    }
    if (Overlay.IsValid() && Screen == EKWScreen::Playing)
    {
        if (!Run.bBlinkedManually && GetPawn() && EyesClosed.IsValid() && ForcedBlink.IsValid())
        {
            Run.ObserveEyes(EyesClosed->GetPropertyValue_InContainer(GetPawn()),
                ForcedBlink->GetPropertyValue_InContainer(GetPawn()));
        }
        if (PreviewCountdown >= 0.f && GetPawn())
        {
            PreviewCountdown -= DeltaTime;
            if (PreviewCountdown <= 0.f)
            {
                PreviewCountdown = -1.f;
                ACharacter* ClosestGhost = nullptr;
                float BestDistanceSq = MAX_flt;
                for (const TWeakObjectPtr<AActor>& Entry : Ghosts)
                {
                    if (ACharacter* Candidate = Cast<ACharacter>(Entry.Get()))
                    {
                        const float DistanceSq = FVector::DistSquared(GetPawn()->GetActorLocation(), Candidate->GetActorLocation());
                        if (DistanceSq < BestDistanceSq)
                        {
                            BestDistanceSq = DistanceSq;
                            ClosestGhost = Candidate;
                        }
                    }
                }
                if (ClosestGhost)
                {
                    PlayerCaught(ClosestGhost);
                    return;
                }
                UE_LOG(LogTemp, Warning, TEXT("Grab preview requires BP_GhostCharacter. Open L_School_B."));
#if WITH_EDITOR
                if (GEngine && GetWorld()->WorldType == EWorldType::PIE)
                {
                    GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Yellow,
                        TEXT("No BP_GhostCharacter found. Open L_School_B and press Play."));
                }
#endif
            }
        }
        UpdateGhostProximity(DeltaTime);
        Interaction->Update(*this, DeltaTime);
        if (LightingManager)
        {
            LightingManager->Update(DeltaTime);
        }
    }
}

void AKWPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
    FinishOpening();
    if (GrabTicker.IsValid())
    {
        FTicker::GetCoreTicker().RemoveTicker(GrabTicker);
        GrabTicker.Reset();
    }
    if (SpawnHandle.IsValid())
    {
        GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
    }
    if (Overlay.IsValid())
    {
        if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
        {
            Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
        }
        Overlay.Reset();
        SaveMasterVolume();
    }
    TitleWidget = nullptr;
    FlashlightWidget = nullptr;
    Super::EndPlay(Reason);
}

bool AKWPlayerController::IsLightingBlackout() const
{
    return LightingManager && LightingManager->IsDark();
}

bool AKWPlayerController::CanStare() const
{
    return Screen == EKWScreen::Playing && GetPawn() &&
        (!EyesClosed.IsValid() || !EyesClosed->GetPropertyValue_InContainer(GetPawn()));
}

void AKWPlayerController::RegisterGhost(AActor* Actor)
{
    if (!Actor || !GhostClass || !Actor->IsA(GhostClass))
    {
        return;
    }
    Ghosts.AddUnique(TWeakObjectPtr<AActor>(Actor));
    UKWGhostSight* Sight = Actor->FindComponentByClass<UKWGhostSight>();
    if (!Sight)
    {
        UClass* SightClass = GhostSightClass.LoadSynchronous();
        Sight = NewObject<UKWGhostSight>(Actor, ensure(SightClass) ? SightClass : UKWGhostSight::StaticClass());
        Sight->RegisterComponent();
    }
    Sight->ObserveFrom(this);

    // The existing ghost broadcasts this parameterless Blueprint dispatcher on contact.
    if (auto* Caught = FindField<UMulticastDelegateProperty>(Actor->GetClass(), TEXT("OnPlayerCaught")))
    {
        FScriptDelegate Callback;
        Callback.BindUFunction(Sight, GET_FUNCTION_NAME_CHECKED(UKWGhostSight, ForwardCatch));
        Caught->AddDelegate(Callback, Actor, Caught->ContainerPtrToValuePtr<void>(Actor));
    }
}

void AKWPlayerController::UpdateGhostProximity(float DeltaSeconds)
{
    const APawn* LocalPlayerPawn = GetPawn();
    constexpr float WarningDistance = 2000.f;
    constexpr float FullWarningDistance = 180.f;
    float NearestSquared = FMath::Square(WarningDistance);
    for (int32 Index = Ghosts.Num() - 1; Index >= 0; --Index)
    {
        const AActor* Ghost = Ghosts[Index].Get();
        if (!Ghost)
        {
            Ghosts.RemoveAtSwap(Index);
        }
        else if (LocalPlayerPawn)
        {
            NearestSquared = FMath::Min(NearestSquared,
                FVector::DistSquared(LocalPlayerPawn->GetActorLocation(), Ghost->GetActorLocation()));
        }
    }

    const float Target = 1.f - FMath::SmoothStep(FullWarningDistance, WarningDistance, FMath::Sqrt(NearestSquared));
    GhostProximity = FMath::FInterpConstantTo(GhostProximity, Target, DeltaSeconds, 1.5f);
}

void AKWPlayerController::SetScreen(EKWScreen NewScreen)
{
    if (NewScreen == EKWScreen::Playing && Screen != EKWScreen::Paused && Screen != EKWScreen::Playing)
    {
        Run.StartTime = GetWorld()->GetTimeSeconds();
    }
    Screen = NewScreen;
    const bool bPlaying = Screen == EKWScreen::Playing;
    if (bPlaying)
    {
        FinishOpening();
    }
    else
    {
        Interaction->LeaveGameplay();
    }
    SetPause(!bPlaying);
    FlushPressedKeys();
    bShowMouseCursor = !bPlaying && Screen != EKWScreen::Opening;
    if (AHUD* HUD = GetHUD())
    {
        HUD->bShowHUD = bPlaying;
    }
    Overlay->Show(Screen);
    if (bPlaying || Screen == EKWScreen::Opening)
    {
        SetInputMode(FInputModeGameOnly());
        SaveMasterVolume();
    }
    else
    {
        FInputModeUIOnly Mode;
        Mode.SetWidgetToFocus(Overlay->GetPrimaryFocus());
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(Mode);
    }
}

void AKWPlayerController::TogglePauseMenu()
{
    if (Overlay.IsValid() && (Screen == EKWScreen::Playing || Screen == EKWScreen::Paused))
    {
        SetScreen(Screen == EKWScreen::Playing ? EKWScreen::Paused : EKWScreen::Playing);
    }
}

#if WITH_EDITOR
bool AKWPlayerController::CanPreviewGrab() const
{
    return GetWorld() && GetWorld()->WorldType == EWorldType::PIE &&
        Screen == EKWScreen::Paused;
}

void AKWPlayerController::PreviewGrabInEditor()
{
    if (!CanPreviewGrab())
    {
        return;
    }
    // Allow the player camera to update after the pause menu closes.
    SetScreen(EKWScreen::Playing);
    PreviewCountdown = 0.65f;
}
#endif

void AKWPlayerController::PlayOrResume()
{
    if (Screen == EKWScreen::Title && Opening.IsValid())
    {
        StartOpening();
    }
    else if (Screen == EKWScreen::Title || Screen == EKWScreen::Paused)
    {
        SetScreen(EKWScreen::Playing);
    }
}

void AKWPlayerController::ToggleTitleSettings()
{
    if (Screen == EKWScreen::Title)
    {
        SetScreen(EKWScreen::TitleSettings);
    }
    else if (Screen == EKWScreen::TitleSettings)
    {
        SaveMasterVolume();
        SetScreen(EKWScreen::Title);
    }
}

void AKWPlayerController::QuitFromTitle()
{
    if (Screen == EKWScreen::Title)
    {
        SaveMasterVolume();
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
    }
}

void AKWPlayerController::RestartLevelFromMenu()
{
    if (Screen != EKWScreen::Paused && Screen != EKWScreen::Caught && Screen != EKWScreen::Escaped)
    {
        return;
    }
    Screen = EKWScreen::Restarting;
    GetGameInstance<UKWGameInstance>()->bRestarting = true;
    SaveMasterVolume();
    SetPause(false);
    const FName Map(*UGameplayStatics::GetCurrentLevelName(this, true));
    UGameplayStatics::OpenLevel(this, Map);
}

void AKWPlayerController::ReturnToTitleFromMenu()
{
    if (Screen != EKWScreen::Paused && Screen != EKWScreen::Caught && Screen != EKWScreen::Escaped)
    {
        return;
    }
    Screen = EKWScreen::Restarting;
    if (UKWGameInstance* Game = GetGameInstance<UKWGameInstance>())
    {
        Game->bRestarting = false;
    }
    SaveMasterVolume();
    SetPause(false);
    const FName Map(*UGameplayStatics::GetCurrentLevelName(this, true));
    UGameplayStatics::OpenLevel(this, Map);
}

void AKWPlayerController::PlayerEscaped()
{
    if (Overlay.IsValid() && Screen == EKWScreen::Playing && Interaction->HasRestoredPower())
    {
        SetScreen(EKWScreen::Escaped);
    }
}

void AKWPlayerController::BeginInteract()
{
    if (Screen == EKWScreen::Playing)
    {
        Interaction->Press(*this);
    }
}

void AKWPlayerController::EndInteract()
{
    Interaction->Release();
}

float AKWPlayerController::GetMasterVolume() const
{
    return GetGameInstance<UKWGameInstance>()->GetVolume();
}

void AKWPlayerController::ChangeMasterVolume(float Value)
{
    GetGameInstance<UKWGameInstance>()->SetVolume(Value);
}

void AKWPlayerController::SaveMasterVolume()
{
    if (UKWGameInstance* Game = GetGameInstance<UKWGameInstance>())
    {
        Game->SaveVolume();
    }
}

UKWMenuWidget* AKWPlayerController::CreateMenuWidget()
{
    const bool bCaught = Screen == EKWScreen::Grabbing || Screen == EKWScreen::Caught;
    const auto& MenuClass = bCaught ? CaughtWidgetClass :
        Screen == EKWScreen::Escaped ? EscapeWidgetClass : PauseWidgetClass;
    UKWMenuWidget* Widget = bCaught ? PendingCaughtMenu : nullptr;
    if (!Widget)
    {
        UClass* WidgetClass = MenuClass.LoadSynchronous();
        if (!ensure(WidgetClass))
        {
            return nullptr;
        }
        Widget = CreateWidget<UKWMenuWidget>(this, WidgetClass);
    }

    // Reuse the widget that supplied the fade color when the catch animation ends.
    PendingCaughtMenu = Screen == EKWScreen::Grabbing ? Widget : nullptr;
    if (Widget && (Screen == EKWScreen::Caught || Screen == EKWScreen::Escaped))
    {
        const float Now = GetWorld()->GetTimeSeconds();
        const float Elapsed = FMath::Max(0.f, Now - Run.StartTime);
        const bool bFadeBackdrop = Screen != EKWScreen::Caught || !Grab.IsValid();
        Widget->ShowResults(Run.Results(Screen == EKWScreen::Escaped, Now,
            Interaction->IsFlashlightPickedUp()), Elapsed, bFadeBackdrop);
    }
    return Widget;
}

UKWTitleWidget* AKWPlayerController::GetOrCreateTitleWidget()
{
    if (!TitleWidget)
    {
        if (UClass* WidgetClass = TitleWidgetClass.LoadSynchronous())
        {
            TitleWidget = CreateWidget<UKWTitleWidget>(this, WidgetClass);
        }
    }
    if (TitleWidget)
    {
        TitleWidget->InitializeTitle(this);
    }
    return TitleWidget;
}

UKWFlashlightWidget* AKWPlayerController::GetOrCreateFlashlightWidget()
{
    if (!FlashlightWidget)
    {
        if (UClass* WidgetClass = FlashlightWidgetClass.LoadSynchronous())
        {
            FlashlightWidget = CreateWidget<UKWFlashlightWidget>(this, WidgetClass);
        }
    }
    if (FlashlightWidget)
    {
        FlashlightWidget->InitializeFlashlightHUD(this);
    }
    return FlashlightWidget;
}
