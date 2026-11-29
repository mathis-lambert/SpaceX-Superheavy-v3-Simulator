#pragma once
#include "CoreMinimal.h"

/** Online corrections to guidance's nominal vehicle and wind model, learnt from
 * the accelerometer's measured specific force. */
struct FRecoveryModelEstimate
{
    // Added to the nominal mass; captures dry-mass and residual-propellant error.
    double MassBiasKg=0;
    // Multiplies the nominal body drag coefficients (grid-fin drag stays nominal).
    double BodyDragScale=1;
    // Added to the forecast surface wind; the altitude profile shape is assumed known.
    FVector SurfaceWindCorrectionMps=FVector::ZeroVector;
    double MassObservedS=0,DragObservedS=0,WindObservedS=0;
};

namespace RecoveryModelEstimation
{
    inline constexpr double TimeConstantS=2.,MaximumMassBiasFraction=.15,MinimumDragScale=.5,MaximumDragScale=1.6;
    inline constexpr double WindTimeConstantS=3.,MaximumWindCorrectionMps=20.,MinimumWindSensitivity=.01;

    /** Powered flight: the accelerometer measures non-gravitational force / true mass. */
    inline void ObserveMass(FRecoveryModelEstimate& E,double NominalMassKg,double NonGravitationalForceN,double SpecificForceMps2,double Dt)
    {
        if(Dt<=0 || NominalMassKg<=0 || SpecificForceMps2<1.)return;
        const double Limit=MaximumMassBiasFraction*NominalMassKg;
        const double Observed=FMath::Clamp(NonGravitationalForceN/SpecificForceMps2-NominalMassKg,-Limit,Limit);
        E.MassBiasKg+=(Observed-E.MassBiasKg)*FMath::Min(1.,Dt/TimeConstantS);
        E.MassObservedS+=Dt;
    }

    /** Unpowered flight: measured drag deceleration against the nominal body and fin drag areas. */
    inline void ObserveDrag(FRecoveryModelEstimate& E,double MeasuredDragMps2,double DynamicPressurePa,double MassKg,
        double NominalBodyCdAM2,double FinCdAM2,double Dt)
    {
        if(Dt<=0 || DynamicPressurePa<1500 || NominalBodyCdAM2<=0 || MassKg<=0)return;
        const double Observed=FMath::Clamp((MeasuredDragMps2*MassKg/DynamicPressurePa-FinCdAM2)/NominalBodyCdAM2,MinimumDragScale,MaximumDragScale);
        E.BodyDragScale+=(Observed-E.BodyDragScale)*FMath::Min(1.,Dt/TimeConstantS);
        E.DragObservedS+=Dt;
    }

    /** Least-squares surface-wind correction from the body aerodynamic residual.
     * Sensitivity columns are the predicted acceleration change per 1 m/s of
     * surface wind along X and Y; weakly observable samples are ignored. */
    inline void ObserveWind(FRecoveryModelEstimate& E,const FVector& ResidualMps2,const FVector& PerWindX,const FVector& PerWindY,double Dt)
    {
        if(Dt<=0)return;
        const double A=PerWindX.SizeSquared(),B=FVector::DotProduct(PerWindX,PerWindY),C=PerWindY.SizeSquared();
        const double Det=A*C-B*B;
        if(FMath::Min(A,C)<FMath::Square(MinimumWindSensitivity) || Det<=1.e-12)return;
        const double Rx=FVector::DotProduct(PerWindX,ResidualMps2),Ry=FVector::DotProduct(PerWindY,ResidualMps2);
        const FVector Step=FVector((C*Rx-B*Ry)/Det,(A*Ry-B*Rx)/Det,0).GetClampedToMaxSize(MaximumWindCorrectionMps);
        E.SurfaceWindCorrectionMps=(E.SurfaceWindCorrectionMps+Step*FMath::Min(1.,Dt/WindTimeConstantS)).GetClampedToMaxSize(MaximumWindCorrectionMps);
        E.WindObservedS+=Dt;
    }
}
