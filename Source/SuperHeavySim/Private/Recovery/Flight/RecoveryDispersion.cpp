#include "Recovery/Flight/RecoveryDispersion.h"
#include "Recovery/Flight/SuperHeavyRecoveryProfile.h"
#include "Recovery/Shared/RecoveryRandom.h"
#include "Dom/JsonObject.h"

FRecoveryDispersion FRecoveryDispersion::Draw(int32 Seed)
{
    FRandomStream Random(Seed);
    const auto Normal=[&Random](double Sigma){return Sigma*FMath::Clamp(RecoveryRandom::Normal(Random),-3.,3.);};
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

void FRecoveryDispersion::WriteJson(FJsonObject& Result) const
{
    const TPair<const TCHAR*,double> Fields[]={
        {TEXT("seed"),double(Seed)},{TEXT("wind_x_mps"),WindDeltaMps.X},{TEXT("wind_y_mps"),WindDeltaMps.Y},
        {TEXT("dry_mass_scale"),DryMassScale},{TEXT("thrust_scale"),ThrustScale},{TEXT("isp_scale"),IspScale},
        {TEXT("drag_scale"),DragScale},{TEXT("normal_force_scale"),NormalForceScale},{TEXT("grid_fin_lift_scale"),GridFinLiftScale},
        {TEXT("upper_stage_mass_scale"),UpperStageMassScale},{TEXT("temperature_delta_k"),TemperatureDeltaK}};
    for(const auto& Field:Fields)Result.SetNumberField(FString(TEXT("dispersion_"))+Field.Key,Field.Value);
}
