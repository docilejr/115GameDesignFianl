#pragma once

struct FKWAchievements
{
    bool bNoFlashlight;
    bool bUnder100Seconds;
    bool bNoManualBlink;
};

// One controller per attempt. World time stops while the pause menu is open.
struct FKWRun
{
    float StartTime = 0.f;
    bool bBlinkedManually = false;

    void ObserveEyes(bool bClosed, bool bForced)
    {
        bBlinkedManually |= bClosed && !bForced;
    }

    FKWAchievements Results(bool bEscaped, float EndTime, bool bPickedUpFlashlight) const
    {
        return {
            bEscaped && !bPickedUpFlashlight,
            bEscaped && EndTime - StartTime < 100.f,
            bEscaped && !bBlinkedManually
        };
    }
};
