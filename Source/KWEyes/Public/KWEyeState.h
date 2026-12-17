#pragma once

// Time advances only while the player controls the character.
struct KWEYES_API FKWEyeState
{
    double OpenSeconds = 0.0;
    float Closure = 0.f;
    float HoldRemaining = 0.f;

    float Fatigue() const;
    bool IsClosed() const { return Closure >= 1.f; }
    void Update(float DeltaSeconds, bool bHeld, bool bPressed);
};
