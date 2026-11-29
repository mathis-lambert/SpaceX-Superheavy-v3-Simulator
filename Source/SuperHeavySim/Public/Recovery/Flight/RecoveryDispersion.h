#pragma once
#include "CoreMinimal.h"

class USuperHeavyRecoveryProfile;

/** One seeded draw of estimated parameter dispersions for Monte Carlo campaigns.
 * The 1-sigma values exercise guidance margins; they are not vehicle data. */
struct SUPERHEAVYSIM_API FRecoveryDispersion
{
    int32 Seed=0;
    FVector WindDeltaMps=FVector::ZeroVector;
    double DryMassScale=1,ThrustScale=1,IspScale=1,DragScale=1,NormalForceScale=1,GridFinLiftScale=1;
    double UpperStageMassScale=1,TemperatureDeltaK=0;

    /** Gaussian draws truncated at three sigma; identical seeds give identical draws. */
    static FRecoveryDispersion Draw(int32 Seed);
    /** Applies the draw to a runtime copy and seeds its navigation sensors. */
    void Apply(USuperHeavyRecoveryProfile& Profile) const;
};
