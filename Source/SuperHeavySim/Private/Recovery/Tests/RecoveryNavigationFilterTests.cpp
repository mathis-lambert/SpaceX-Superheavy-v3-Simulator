#include "Recovery/Flight/RecoveryNavigationFilter.h"
#include "Recovery/Flight/RecoveryAtmosphere.h"
#include "Recovery/Shared/FlightGeometry.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    // Analytic powered arc: constant thrust acceleration plus local radial gravity.
    struct FTrajectory
    {
        FVector P=FVector(0,0,500),V=FVector(0,0,0);
        void Advance(double Dt)
        {
            const double G=RecoveryAtmosphere::Sample(FlightGeometry::AltitudeM(P*100.),0).Gravity;
            const FVector A=FVector(4,-2,28)+(FlightGeometry::EarthCenterCm()/100.-P).GetSafeNormal()*G;
            P+=V*Dt+A*(.5*Dt*Dt);V+=A*Dt;
        }
        FRecoveryBodyKinematics Body() const { FRecoveryBodyKinematics B;B.OriginM=P;B.VelocityMps=V;return B; }
    };
    FRecoveryNavigationFilter Fly(const FRecoveryNavigationSensors& Sensors,double Seconds,FRecoveryBodyKinematics& Last)
    {
        FRecoveryNavigationFilter Filter;Filter.Reset(Sensors);FTrajectory T;
        Last=Filter.Step(T.Body(),1./120.);
        for(int32 I=0;I<Seconds*120;++I){T.Advance(1./120.);Last=Filter.Step(T.Body(),1./120.);}
        return Filter;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRecoveryNavigationFilterTest,"Recovery.Physics.NavigationFilter",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRecoveryNavigationFilterTest::RunTest(const FString&)
{
    FRecoveryBodyKinematics Estimate;
    FRecoveryNavigationSensors Perfect;Perfect.GnssHorizontalSigmaM=Perfect.GnssVerticalSigmaM=Perfect.GnssVelocitySigmaMps=0;
    Perfect.AccelerometerNoiseMps2RtHz=Perfect.AccelerometerBiasMps2=0;
    auto Filter=Fly(Perfect,30,Estimate);
    TestTrue(TEXT("Noise-free sensors reproduce the trajectory"),Filter.GetPeakPositionErrorM()<1.e-3);

    FRecoveryNavigationSensors Inertial;Inertial.GnssRateHz=0;
    Filter=Fly(Inertial,30,Estimate);
    TestTrue(TEXT("Accelerometer bias alone makes the estimate drift"),Filter.GetPositionErrorM()>.1);

    const FRecoveryNavigationSensors Defaults;
    Filter=Fly(Defaults,120,Estimate);
    TestTrue(TEXT("GNSS updates bound position error to decimetres"),Filter.GetPeakPositionErrorM()<.2);
    TestTrue(TEXT("GNSS updates bound velocity error"),Filter.GetPeakVelocityErrorMps()<.2);
    FRecoveryBodyKinematics Repeat;Fly(Defaults,120,Repeat);
    TestTrue(TEXT("A seed reproduces the same sensor history"),Repeat.OriginM.Equals(Estimate.OriginM,0.) && Repeat.VelocityMps.Equals(Estimate.VelocityMps,0.));
    FRecoveryNavigationSensors Other=Defaults;Other.Seed=2;Fly(Other,120,Repeat);
    TestFalse(TEXT("A different seed draws different noise"),Repeat.OriginM.Equals(Estimate.OriginM,0.));

    FRecoveryNavigationSensors Ideal;Ideal.bIdeal=true;
    Filter=Fly(Ideal,5,Estimate);
    TestEqual(TEXT("Ideal navigation reports no estimation error"),Filter.GetPeakPositionErrorM(),0.);
    return true;
}
#endif
