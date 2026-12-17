#include "KWPlayerController.h"
#include "Containers/Ticker.h"
#include "KWFuseInteraction.h"
#include "KWGameInstance.h"
#include "KWGhostSight.h"
#include "KWHorrorCameraManager.h"
#include "SKWOverlay.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

AKWPlayerController::AKWPlayerController()
{
    PlayerCameraManagerClass = AKWHorrorCameraManager::StaticClass();
    Interaction = CreateDefaultSubobject<UKWFuseInteraction>(TEXT("FuseInteraction"));
    static ConstructorHelpers::FClassFinder<ACharacter> Ghost(TEXT("/Game/GhostAI/BP_GhostCharacter"));
    GhostClass = Ghost.Class;
}

bool AKWPlayerController::InputKey(FKey Key, EInputEvent EventType, float AmountDepressed, bool bGamepad)
{
    if (Key == EKeys::Q && Screen == EKWScreen::Playing)
    {
        if (EventType == IE_Pressed || EventType == IE_DoubleClick)
        {
            bBlinkPressed = true;
            bBlinkHeld = true;
        }
        else if (EventType == IE_Released)
        {
            bBlinkHeld = false;
        }
    }
    return Super::InputKey(Key, EventType, AmountDepressed, bGamepad);
}

void AKWPlayerController::FlushPressedKeys()
{
    bBlinkHeld = false;
    bBlinkPressed = false;
    Super::FlushPressedKeys();
}

void AKWPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindAction("KWPause", IE_Pressed, this, &AKWPlayerController::TogglePauseMenu).bExecuteWhenPaused = true;
    // A pawn with the repair Blueprint must still receive its raw E press and release.
    InputComponent->BindAction("KWInteract", IE_Pressed, this, &AKWPlayerController::BeginInteract).bConsumeInput = false;
    InputComponent->BindAction("KWInteract", IE_Released, this, &AKWPlayerController::EndInteract).bConsumeInput = false;
}

void AKWPlayerController::BeginPlay()
{
    Super::BeginPlay();
    TryInitialize();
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

    SpawnHandle = GetWorld()->AddOnActorSpawnedHandler(
        FOnActorSpawned::FDelegate::CreateUObject(this, &AKWPlayerController::RegisterGhost));
    for (TActorIterator<ACharacter> It(GetWorld(), GhostClass); It; ++It)
    {
        RegisterGhost(*It);
    }

    SAssignNew(Overlay, SKWOverlay).Owner(this);
    Local->ViewportClient->AddViewportWidgetContent(Overlay.ToSharedRef(), 100);
    Game->ApplyVolume(GetWorld());
    const bool bPreview = !Game->bRestarting && FParse::Param(FCommandLine::Get(), TEXT("KWPreviewGrab"));
    PreviewCountdown = bPreview ? 1.25f : -1.f;
    SetScreen((Game->bRestarting || bPreview) ? EKWScreen::Playing : EKWScreen::Title);
    Game->bRestarting = false;
}

void AKWPlayerController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    if (!Overlay.IsValid())
    {
        TryInitialize(); // A local player or viewport may arrive after BeginPlay in PIE.
    }
    if (Overlay.IsValid() && Screen == EKWScreen::Playing)
    {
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
        if (GetPawn())
        {
            Blink.Update(DeltaTime, bBlinkHeld, bBlinkPressed);
            bBlinkPressed = false;
        }
        UpdateGhostProximity(DeltaTime);
        Interaction->Update(*this, DeltaTime);
    }
}

void AKWPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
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
    Super::EndPlay(Reason);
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
        Sight = NewObject<UKWGhostSight>(Actor);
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
    Screen = NewScreen;
    const bool bPlaying = Screen == EKWScreen::Playing;
    if (!bPlaying)
    {
        Interaction->LeaveGameplay();
    }
    SetPause(!bPlaying);
    FlushPressedKeys();
    bShowMouseCursor = !bPlaying;
    if (AHUD* HUD = GetHUD())
    {
        HUD->bShowHUD = bPlaying;
    }
    Overlay->Show(Screen);
    if (bPlaying)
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
        (Screen == EKWScreen::Title || Screen == EKWScreen::Paused);
}

void AKWPlayerController::PreviewBlinkInEditor()
{
    if (CanPreviewGrab())
    {
        PreviewCountdown = -1.f;
        Blink = FKWEyeState();
        Blink.OpenSeconds = 15.0;
        PlayOrResume();
    }
}

void AKWPlayerController::PreviewGrabInEditor()
{
    if (!CanPreviewGrab())
    {
        return;
    }
    // Allow the player camera to update after the title screen releases pause.
    PlayOrResume();
    PreviewCountdown = 0.65f;
}
#endif

void AKWPlayerController::PlayOrResume()
{
    if (Screen == EKWScreen::Title || Screen == EKWScreen::Paused)
    {
        SetScreen(EKWScreen::Playing);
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
