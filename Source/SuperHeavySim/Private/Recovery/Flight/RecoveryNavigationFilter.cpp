#include "Recovery/Flight/RecoveryNavigationFilter.h"
#include "Recovery/Flight/RecoveryAtmosphere.h"
#include "Recovery/Shared/FlightGeometry.h"
#include "Recovery/Shared/RecoveryRandom.h"

void FRecoveryNavigationFilter::Reset(const FRecoveryNavigationSensors& Configuration)
{
    Sensors=Configuration;Random.Initialize(Sensors.Seed);
    bInitialized=false;GnssClockS=0;Errors=FRecoveryNavigationErrors();MeasuredSpecificForceMps2=FVector::ZeroVector;
    // A constant accelerometer bias per axis for the whole mission.
    BiasMps2=Gaussian(FVector(Sensors.AccelerometerBiasMps2));
}

FVector FRecoveryNavigationFilter::Gaussian(const FVector& Sigma)
{
    const double X=RecoveryRandom::Normal(Random),Y=RecoveryRandom::Normal(Random),Z=RecoveryRandom::Normal(Random);
    return FVector(X*Sigma.X,Y*Sigma.Y,Z*Sigma.Z);
}

FVector FRecoveryNavigationFilter::GravityAt(const FVector& PositionM)
{
    const FVector ToCentre=FlightGeometry::EarthCenterCm()/100.-PositionM;
    const double Distance=ToCentre.Size();
    return ToCentre*(RecoveryAtmosphere::GravityMps2(Distance-FlightGeometry::EarthRadiusM)/Distance);
}

FRecoveryBodyKinematics FRecoveryNavigationFilter::Step(const FRecoveryBodyKinematics& Truth,double Dt)
{
    const FVector PositionSigma(Sensors.GnssHorizontalSigmaM,Sensors.GnssHorizontalSigmaM,Sensors.GnssVerticalSigmaM);
    if(!bInitialized)
    {
        // The pad position and rest state are surveyed before launch.
        bInitialized=true;PositionM=Truth.OriginM;VelocityMps=Truth.VelocityMps;
        for(int32 I=0;I<3;++I)Axes[I]={FMath::Square(PositionSigma[I]),0,FMath::Square(Sensors.GnssVelocitySigmaMps)};
    }
    else if(Dt>0 && FMath::IsFinite(Dt))
    {
        // The accelerometer senses all non-gravitational loads, contacts included.
        // The solver applied gravity at the start of the step, so remove it there.
        const FVector SpecificForce=(Truth.VelocityMps-PreviousTruth.VelocityMps)/Dt-GravityAt(PreviousTruth.OriginM);
        MeasuredSpecificForceMps2=SpecificForce+BiasMps2+Gaussian(FVector(Sensors.AccelerometerNoiseMps2RtHz/FMath::Sqrt(Dt)));
        const FVector Acceleration=MeasuredSpecificForceMps2+GravityAt(PositionM);
        PositionM+=VelocityMps*Dt+Acceleration*(.5*Dt*Dt);VelocityMps+=Acceleration*Dt;
        const double Q=FMath::Square(Sensors.AccelerometerNoiseMps2RtHz)+FMath::Square(Sensors.AccelerometerBiasMps2);
        for(auto& A:Axes)
        {
            const double Ppp=A.Ppp+2*Dt*A.Ppv+Dt*Dt*A.Pvv+Q*Dt*Dt*Dt/3,Ppv=A.Ppv+Dt*A.Pvv+Q*Dt*Dt/2,Pvv=A.Pvv+Q*Dt;
            A={Ppp,Ppv,Pvv};
        }
        GnssClockS+=Dt;
        if(Sensors.GnssRateHz>0 && GnssClockS>=1./Sensors.GnssRateHz)
        {
            GnssClockS-=1./Sensors.GnssRateHz;
            const FVector MeasuredPosition=Truth.OriginM+Gaussian(PositionSigma);
            const FVector MeasuredVelocity=Truth.VelocityMps+Gaussian(FVector(Sensors.GnssVelocitySigmaMps));
            for(int32 I=0;I<3;++I)
            {
                // Two-state update with direct position and velocity observations.
                auto& A=Axes[I];
                const double Rp=FMath::Square(PositionSigma[I]),Rv=FMath::Square(Sensors.GnssVelocitySigmaMps);
                const double S00=A.Ppp+Rp,S01=A.Ppv,S11=A.Pvv+Rv,Det=S00*S11-S01*S01;
                if(Det<=0)continue;
                const double I00=S11/Det,I01=-S01/Det,I11=S00/Det;
                const double K00=A.Ppp*I00+A.Ppv*I01,K01=A.Ppp*I01+A.Ppv*I11;
                const double K10=A.Ppv*I00+A.Pvv*I01,K11=A.Ppv*I01+A.Pvv*I11;
                const double Rx=MeasuredPosition[I]-PositionM[I],Rvel=MeasuredVelocity[I]-VelocityMps[I];
                PositionM[I]+=K00*Rx+K01*Rvel;VelocityMps[I]+=K10*Rx+K11*Rvel;
                const double Ppp=(1-K00)*A.Ppp-K01*A.Ppv,Ppv=(1-K00)*A.Ppv-K01*A.Pvv,Pvv=-K10*A.Ppv+(1-K11)*A.Pvv;
                A={Ppp,Ppv,Pvv};
            }
        }
    }
    PreviousTruth=Truth;
    Errors.PositionM=(PositionM-Truth.OriginM).Size();
    Errors.PeakPositionM=FMath::Max(Errors.PeakPositionM,Errors.PositionM);
    Errors.PeakVelocityMps=FMath::Max(Errors.PeakVelocityMps,(VelocityMps-Truth.VelocityMps).Size());
    FRecoveryBodyKinematics Estimate=Truth;Estimate.OriginM=PositionM;Estimate.VelocityMps=VelocityMps;
    return Estimate;
}
