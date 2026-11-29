#pragma once
#include "Recovery/Flight/RecoveryDynamicsModel.h"
#include "Math/RandomStream.h"

/** Estimated onboard sensor quality in SI units. The defaults describe an
 * RTK-aided inertial system; no published Super Heavy sensor data is used. */
struct FRecoveryNavigationSensors
{
    // Explicit truth navigation for fixtures that test guidance logic only.
    bool bIdeal=false;
    int32 Seed=1;
    double GnssRateHz=10,GnssHorizontalSigmaM=.03,GnssVerticalSigmaM=.05,GnssVelocitySigmaMps=.02;
    double AccelerometerNoiseMps2RtHz=.02,AccelerometerBiasMps2=.003;
};

/** Inertial propagation with GNSS position/velocity updates: one two-state Kalman
 * filter per world axis. Accelerometers measure the solver body's specific force
 * with a constant bias and white noise. Attitude and angular rate remain solver
 * truth; star-tracker, gyro and lever-arm errors are not modelled. */
class FRecoveryNavigationFilter
{
public:
    void Reset(const FRecoveryNavigationSensors& Configuration);
    /** Returns the estimated body kinematics for this physical sample. */
    FRecoveryBodyKinematics Step(const FRecoveryBodyKinematics& Truth,double Dt);
    double GetPositionErrorM() const { return PositionErrorM; }
    double GetPeakPositionErrorM() const { return PeakPositionErrorM; }
    double GetPeakVelocityErrorMps() const { return PeakVelocityErrorMps; }
private:
    struct FAxis { double Ppp=0,Ppv=0,Pvv=0; };
    FRecoveryNavigationSensors Sensors;
    FRandomStream Random;
    bool bInitialized=false;
    FVector PositionM=FVector::ZeroVector,VelocityMps=FVector::ZeroVector;
    FVector PreviousTruthPositionM=FVector::ZeroVector,PreviousTruthVelocityMps=FVector::ZeroVector,BiasMps2=FVector::ZeroVector;
    FAxis Axes[3];
    double GnssClockS=0;
    double PositionErrorM=0,VelocityErrorMps=0,PeakPositionErrorM=0,PeakVelocityErrorMps=0;
    FVector Gaussian(const FVector& Sigma);
    static FVector GravityAt(const FVector& PositionM);
};
