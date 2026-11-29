#include "Recovery/Flight/RecoveryDispersion.h"
#include "Recovery/Flight/SuperHeavyRecoveryProfile.h"
#include "Math/RandomStream.h"

FRecoveryDispersion FRecoveryDispersion::Draw(int32 Seed)
{
    FRandomStream Random(Seed);
    const auto Normal=[&Random](double Sigma)
    {
        const double U=FMath::Max(1.e-12,double(Random.GetFraction())),V=Random.GetFraction();
        return Sigma*FMath::Clamp(FMath::Sqrt(-2*FMath::Loge(U))*FMath::Cos(2*UE_DOUBLE_PI*V),-3.,3.);
    };
    FRecoveryDispersion D;D.Seed=Seed;
    D.WindDeltaMps=FVector(Normal(4),Normal(4),0);
    D.DryMassScale=1+Normal(.02);
    D.ThrustScale=1+Normal(.01);
    D.IspScale=1+Normal(.005);
    D.DragScale=1+Normal(.1);
    D.NormalForceScale=1+Normal(.1);
    D.GridFinLiftScale=1+Normal(.1);
    D.UpperStageMassScale=1+Normal(.01);
    D.TemperatureDeltaK=Normal(5);
    return D;
}

void FRecoveryDispersion::Apply(USuperHeavyRecoveryProfile& P) const
{
    P.WindVelocityMps+=WindDeltaMps;
    P.DryMassKg*=DryMassScale;
    P.EngineThrustN*=ThrustScale;
    P.SpecificImpulseSeaLevelS*=IspScale;P.SpecificImpulseVacuumS*=IspScale;
    P.AxialDragCoefficient*=DragScale;P.TailFirstDragCoefficient*=DragScale;
    P.BodyNormalCoefficient*=NormalForceScale;
    P.GridFinLiftSlope*=GridFinLiftScale;
    // Starship dry mass is kept; dispersed loading changes its propellant.
    P.UpperStageMassKg=P.UpperStageDryMassKg+(P.UpperStageMassKg-P.UpperStageDryMassKg)*UpperStageMassScale;
    P.SeaLevelTemperatureOffsetK+=TemperatureDeltaK;
    P.NavigationSeed=Seed;
}
