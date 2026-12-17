#pragma once

// Time advances only while the player controls the character.
struct FKWBlink
{
    double OpenSeconds = 0.0;
    float Closure = 0.f;
    float HoldRemaining = 0.f;

    float Fatigue() const
    {
        if (OpenSeconds <= 10.0)
        {
            return 0.f;
        }
        const float T = OpenSeconds >= 18.0 ? 1.f : float((OpenSeconds - 10.0) / 8.0);
        return T * T * (3.f - 2.f * T);
    }

    bool IsClosed() const { return Closure >= 1.f; }

    void Update(float DeltaSeconds, bool bHeld, bool bPressed)
    {
        if (Closure == 0.f)
        {
            OpenSeconds += DeltaSeconds;
        }
        if (OpenSeconds >= 18.0 - 0.00001 && HoldRemaining <= 0.f)
        {
            HoldRemaining = 0.55f;
        }
        else if ((bPressed || bHeld) && !IsClosed() && HoldRemaining <= 0.f)
        {
            // Even a quick tap has to complete a real blink before fatigue resets.
            HoldRemaining = 0.16f;
        }

        if (HoldRemaining > 0.f || bHeld)
        {
            if (!IsClosed())
            {
                Closure += DeltaSeconds / 0.09f;
                if (Closure >= 1.f)
                {
                    Closure = 1.f;
                    OpenSeconds = 0.0;
                }
            }
            else if (HoldRemaining > 0.f)
            {
                HoldRemaining -= DeltaSeconds;
            }
        }
        else if (Closure > 0.f)
        {
            Closure -= DeltaSeconds / 0.14f;
            if (Closure < 0.f)
            {
                Closure = 0.f;
            }
        }
    }
};
