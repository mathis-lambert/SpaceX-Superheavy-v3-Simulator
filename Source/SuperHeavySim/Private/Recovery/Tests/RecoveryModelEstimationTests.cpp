#include "Recovery/Flight/RecoveryModelEstimation.h"
#include "Recovery/Flight/RecoveryAtmosphere.h"
#include "Recovery/Flight/RecoveryPhysicsComponent.h"
#include "Recovery/Flight/SuperHeavyRecoveryProfile.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRecoveryModelEstimationTest,"Recovery.Physics.ModelEstimation",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRecoveryModelEstimationTest::RunTest(const FString&)
{
    constexpr double Dt=1./120.;
    // Mass: the accelerometer reads non-gravitational force over the true mass.
    FRecoveryModelEstimate E;
    for(int32 I=0;I<120*15;++I)RecoveryModelEstimation::ObserveMass(E,300000,3.e7,3.e7/306000,Dt);
    TestTrue(TEXT("Mass bias converges to the true dry-mass error"),FMath::Abs(E.MassBiasKg-6000)<10);

    // Drag: measured deceleration with 20 % more body drag than nominal.
    const double Q=20000,Mass=300000,Body=100,Fin=30;
    for(int32 I=0;I<120*15;++I)RecoveryModelEstimation::ObserveDrag(E,Q*(Body*1.2+Fin)/Mass,Q,Mass,Body,Fin,Dt);
    TestTrue(TEXT("Body drag scale converges"),FMath::Abs(E.BodyDragScale-1.2)<1.e-3);
    FRecoveryModelEstimate Thin;
    RecoveryModelEstimation::ObserveDrag(Thin,.1,500,Mass,Body,Fin,Dt);
    TestEqual(TEXT("Thin air gives no drag observation"),Thin.DragObservedS,0.);

    // Wind: the aerodynamic residual of a slow, upright descent recovers the surface wind error.
    const auto Config=URecoveryPhysicsComponent::BuildConfiguration(*GetDefault<USuperHeavyRecoveryProfile>());
    const FVector Forecast(0,4,0),Truth=Forecast+FVector(3,-2,0),Velocity(-20,5,-60);
    const double Height=800;
    const auto Air=RecoveryAtmosphere::Sample(Height);
    const auto Accel=[&](const FVector& Surface)
    {
        const FVector Relative=Velocity-RecoveryAtmosphere::WindAt(Surface,Height,1.);
        return RecoveryAerodynamics::BodyForceN(Config,FQuat::Identity,Relative,.5*Air.Density*Relative.SizeSquared(),Relative.Size()/Air.SoundSpeed)/Mass;
    };
    FRecoveryModelEstimate W;
    for(int32 I=0;I<120*20;++I)
    {
        const FVector Surface=Forecast+W.SurfaceWindCorrectionMps,Current=Accel(Surface);
        RecoveryModelEstimation::ObserveWind(W,Accel(Truth)-Current,Accel(Surface+FVector::ForwardVector)-Current,Accel(Surface+FVector::RightVector)-Current,Dt);
    }
    TestTrue(TEXT("Surface wind correction converges"),W.SurfaceWindCorrectionMps.Equals(Truth-Forecast,.05));
    FRecoveryModelEstimate Blind;
    RecoveryModelEstimation::ObserveWind(Blind,FVector(1,0,0),FVector::ZeroVector,FVector::ZeroVector,Dt);
    TestTrue(TEXT("Unobservable wind is left unchanged"),Blind.SurfaceWindCorrectionMps.IsZero());
    return true;
}
#endif
