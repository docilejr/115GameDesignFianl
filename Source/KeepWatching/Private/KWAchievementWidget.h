#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KWAchievements.h"
#include "KWAchievementWidget.generated.h"

class UImage;

UCLASS()
class UKWAchievementWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void ShowResults(const FKWAchievements& Results);

private:
    UPROPERTY(meta = (BindWidget))
    UImage* FlashlightStar = nullptr;

    UPROPERTY(meta = (BindWidget))
    UImage* ClockStar = nullptr;

    UPROPERTY(meta = (BindWidget))
    UImage* EyeStar = nullptr;
};
