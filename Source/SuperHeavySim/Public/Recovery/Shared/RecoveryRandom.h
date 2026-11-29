#pragma once
#include "CoreMinimal.h"
#include "Math/RandomStream.h"

namespace RecoveryRandom
{
    /** Standard normal draw (Box-Muller) from a seeded stream; reproducible per seed. */
    inline double Normal(FRandomStream& Random)
    {
        const double U=FMath::Max(1.e-12,double(Random.GetFraction())),V=Random.GetFraction();
        return FMath::Sqrt(-2*FMath::Loge(U))*FMath::Cos(2*UE_DOUBLE_PI*V);
    }
}
