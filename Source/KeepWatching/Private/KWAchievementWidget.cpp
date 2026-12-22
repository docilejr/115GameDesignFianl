#include "KWAchievementWidget.h"
#include "Components/Image.h"

void UKWAchievementWidget::ShowResults(const FKWAchievements& Results)
{
    const FLinearColor Locked(0.15f, 0.15f, 0.15f);
    FlashlightStar->SetColorAndOpacity(Results.bNoFlashlight ? FLinearColor::White : Locked);
    ClockStar->SetColorAndOpacity(Results.bUnder100Seconds ? FLinearColor::White : Locked);
    EyeStar->SetColorAndOpacity(Results.bNoManualBlink ? FLinearColor::White : Locked);
}
