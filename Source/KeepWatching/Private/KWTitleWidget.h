#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KWTitleWidget.generated.h"

class AKWPlayerController;
class UButton;
class UImage;

UCLASS(Blueprintable)
class UKWTitleWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void InitializeTitle(AKWPlayerController* InOwner);
    TSharedPtr<SWidget> GetPrimaryFocusWidget() const;

    UFUNCTION(BlueprintCallable, Category = "Title")
    void HandleStartClicked();

    UFUNCTION(BlueprintCallable, Category = "Title")
    void HandleSettingsClicked();

    UFUNCTION(BlueprintCallable, Category = "Title")
    void HandleQuitClicked();

#if WITH_EDITOR
    UFUNCTION(BlueprintCallable, Category = "KeepWatching|Editor")
    static bool CreateOrUpdateTitleBlueprint();
#endif

protected:
    virtual void NativeConstruct() override;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
    UImage* TitleImage = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
    UButton* StartButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
    UButton* SettingsButton = nullptr;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
    UButton* QuitButton = nullptr;

private:
    TWeakObjectPtr<AKWPlayerController> OwnerController;
};
