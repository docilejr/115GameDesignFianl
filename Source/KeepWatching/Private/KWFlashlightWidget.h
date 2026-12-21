#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KWFlashlightWidget.generated.h"

class AKWPlayerController;
class UImage;
class UProgressBar;
class UTextBlock;

UCLASS(Blueprintable)
class UKWFlashlightWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void InitializeFlashlightHUD(AKWPlayerController* InOwner);

    UFUNCTION(BlueprintCallable, Category = "Flashlight")
    void RefreshBatteryDisplay();

    // Blueprint hook called whenever battery state refreshes, allowing further visual customization in UE Editor.
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Flashlight")
    void OnBatteryUpdated(float BatteryPercent, bool bIsFlashlightOn);
    virtual void OnBatteryUpdated_Implementation(float BatteryPercent, bool bIsFlashlightOn);

#if WITH_EDITOR
    UFUNCTION(BlueprintCallable, Category = "KeepWatching|Editor")
    static bool CreateOrUpdateFlashlightBlueprint();
#endif

protected:
    virtual void NativeConstruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UImage* FlashlightIcon = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UProgressBar* BatteryBar = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UTextBlock* BatteryPercentText = nullptr;

    // Horizontal UV span [MinU, MaxU] of the visible fill bars inside KW-Flash-03.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Appearance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float FillMinU = 0.2581f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Appearance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float FillMaxU = 0.7988f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Appearance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float LowBatteryThreshold = 0.20f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Appearance")
    FLinearColor NormalBarColor = FLinearColor(0.95f, 0.95f, 0.90f, 1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Appearance")
    FLinearColor LowBatteryColor = FLinearColor(0.92f, 0.28f, 0.18f, 1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Appearance")
    FLinearColor IconOnTint = FLinearColor(1.0f, 0.96f, 0.86f, 1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Appearance")
    FLinearColor IconOffTint = FLinearColor(0.62f, 0.65f, 0.64f, 0.80f);

private:
    TWeakObjectPtr<AKWPlayerController> OwnerController;
};
