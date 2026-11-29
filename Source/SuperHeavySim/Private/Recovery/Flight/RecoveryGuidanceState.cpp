#include "Recovery/Flight/RecoveryGuidanceModel.h"
#include "Recovery/Flight/RecoveryAtmosphere.h"
#include "Recovery/Shared/FlightGeometry.h"
#include "Recovery/Flight/RecoveryApproachGeometry.h"

void FRecoveryGuidanceModel::Reset(const FRecoveryGuidanceConfiguration& Configuration)
{
    Config=Configuration;State=FRecoveryGuidanceState();State.Events.Reserve(16);
    PredictorClock=0;TerminalClock=0;LandingPredictionClock=0;LandingEngineGroup=13;
    NominalTailFirstDragCoefficient=Config.TailFirstDragCoefficient;NominalAxialDragCoefficient=Config.AxialDragCoefficient;
    ForecastSurfaceWindMps=Config.WindVelocityMps;
}
void FRecoveryGuidanceModel::Transition(ERecoveryPhase Phase,ERecoveryGuidanceReason Reason)
{
    State.Phase=Phase;State.PhaseTimeS=0;
    State.Events.Add({Phase,Reason,State.MissionTimeS,State.SampleTimeS,State.Navigation.AltitudeM,State.Navigation.MassKg});
}
void FRecoveryGuidanceModel::Fail(ERecoveryGuidanceReason Reason)
{
    if(State.Phase!=ERecoveryPhase::Aborted)Transition(ERecoveryPhase::Aborted,Reason);
    State.ResultReason=Reason;State.bResultReady=true;State.bSuccess=false;
}
FVector FRecoveryGuidanceModel::WindAt(double Height) const
{
    return RecoveryAtmosphere::WindAt(Config.WindVelocityMps,Height,Experiment.WindScale);
}
void FRecoveryGuidanceModel::Navigate(const FRecoveryDynamicsState& Dynamics,bool Separated)
{
    State.Navigation=RecoveryNavigation::Evaluate(Config,Body,Dynamics.PropellantKg,Dynamics.RcsPropellantKg,
        Separated?0.:Dynamics.AttachedUpperStageKg,Experiment);
    State.Navigation.MassKg+=State.ModelEstimate.MassBiasKg;
}

void FRecoveryGuidanceModel::EstimateModel(const FRecoveryDynamicsState& Dynamics,const FRecoveryDynamicsCommand& External,double Dt)
{
    if(!State.bFlightStarted || State.Phase<ERecoveryPhase::Ascent || State.Phase>=ERecoveryPhase::Captured || External.SupportContactCount>0)return;
    const auto& N=State.Navigation;
    const FVector& Measured=External.MeasuredSpecificForceMps2;
    auto& E=State.ModelEstimate;
    // Wind: compare the measured body aerodynamic acceleration (accelerometer minus
    // engine, jet, fin, vent and staging loads) with the nominal model's prediction.
    if(N.DynamicPressurePa>100)
    {
        FVector Known=FVector::ZeroVector;
        for(const auto& Force:Dynamics.Forces)
            if(Force.Kind!=ERecoveryForceKind::Gravity && Force.Kind!=ERecoveryForceKind::Aerodynamic && Force.Kind!=ERecoveryForceKind::Water)Known+=Force.ForceN;
        const auto Air=RecoveryAtmosphere::Sample(N.AltitudeM,Config.SeaLevelTemperatureOffsetK);
        const auto Predict=[&](const FVector& SurfaceWind)
        {
            const FVector Relative=N.VelocityMps-RecoveryAtmosphere::WindAt(SurfaceWind,N.AltitudeM,Experiment.WindScale);
            return RecoveryAerodynamics::BodyForceN(Config,Body.Rotation,Relative,.5*Air.Density*Relative.SizeSquared(),
                Relative.Size()/Air.SoundSpeed)/N.MassKg;
        };
        const FVector Current=Predict(Config.WindVelocityMps);
        RecoveryModelEstimation::ObserveWind(E,Measured-Known/N.MassKg-Current,
            Predict(Config.WindVelocityMps+FVector::ForwardVector)-Current,Predict(Config.WindVelocityMps+FVector::RightVector)-Current,Dt);
        // Every wind consumer in guidance reads the corrected surface wind.
        Config.WindVelocityMps=ForecastSurfaceWindMps+E.SurfaceWindCorrectionMps;
    }
    // Learn the booster alone: the attached stack's mass error leaves with the upper stage.
    if(!External.bSeparated || State.Phase<ERecoveryPhase::Separation)return;
    if(Dynamics.ThrustN>1.e6)
    {
        // Engine, aerodynamic, fin, jet and vent loads are measured or commanded;
        // only gravity is excluded from the accelerometer comparison.
        FVector NonGravitational=FVector::ZeroVector;
        for(const auto& Force:Dynamics.Forces)if(Force.Kind!=ERecoveryForceKind::Gravity)NonGravitational+=Force.ForceN;
        RecoveryModelEstimation::ObserveMass(E,N.MassKg-E.MassBiasKg,NonGravitational.Size(),Measured.Size(),Dt);
    }
    else if(Dynamics.ThrustN<1 && (State.Phase==ERecoveryPhase::Coast || State.Phase==ERecoveryPhase::Entry))
    {
        const FVector Air=N.VelocityMps-WindAt(N.AltitudeM);
        const double MachRise=1+.2*FMath::Exp(-FMath::Square((N.Mach-1)/.3));
        RecoveryModelEstimation::ObserveDrag(E,-FVector::DotProduct(Measured,Air.GetSafeNormal()),N.DynamicPressurePa,N.MassKg,
            Config.DragAreaM2*NominalTailFirstDragCoefficient*MachRise,3*Config.GridFinAreaM2*Config.GridFinDragCoefficient,Dt);
        // Every predictor reads the corrected body drag from the guidance configuration.
        Config.TailFirstDragCoefficient=NominalTailFirstDragCoefficient*E.BodyDragScale;
        Config.AxialDragCoefficient=NominalAxialDragCoefficient*E.BodyDragScale;
    }
}

void FRecoveryGuidanceModel::AuditFrontApproach()
{
    if(State.Phase<ERecoveryPhase::Separation || State.Phase>ERecoveryPhase::Captured)return;
    const auto& N=State.Navigation;
    State.MinimumMastFrontMarginM=FMath::Min(State.MinimumMastFrontMarginM,
        RecoveryApproach::MastFrontMargin(N.BasePositionM,Body.Rotation.GetUpVector(),Config.TowerWorldM,Config.TowerRotation));
    if(N.AltitudeM-Config.CaptureWorldM.Z>=RecoveryApproach::FinalApproachHeightM)return;
    ++State.FrontApproachSamples;
    const FVector LugMid=(Config.CatchLugPlusM+Config.CatchLugMinusM)*.5;
    const FQuat CaptureQ=Config.TowerRotation*FQuat(FVector::UpVector,FMath::DegreesToRadians(Config.CaptureHeadingDeg));
    const FVector Fitting=N.BasePositionM+Body.Rotation.RotateVector(LugMid);
    const FVector Target=Config.CaptureWorldM+CaptureQ.RotateVector(LugMid);
    State.MinimumFrontCorridorMarginM=FMath::Min(State.MinimumFrontCorridorMarginM,
        RecoveryApproach::CorridorMargin(Fitting,Target,Config.TowerRotation));
    const FVector Local=Config.TowerRotation.UnrotateVector(Fitting-Target);
    const FVector V=Config.TowerRotation.UnrotateVector(N.VelocityMps);
    if(Local.X>40 && Local.X<250 && RecoveryApproach::CorridorMargin(Fitting,Target,Config.TowerRotation)>=0 &&
        V.X<-.1 && N.HeadingErrorDeg<5.)State.bFrontIngressVerified=true;
}

void FRecoveryGuidanceModel::Step(const FRecoveryBodyKinematics& Kinematics,const FRecoveryDynamicsState& Dynamics,
    const FRecoveryDynamicsCommand& External,double Dt)
{
    if(Dt<=0 || !FMath::IsFinite(Dt))return;
    Body=Kinematics;Experiment=External.Experiment.AtTime(State.MissionTimeS);
    State.Command=External;
    State.Command.Experiment=Experiment;
    Navigate(Dynamics,External.bSeparated);
    EstimateModel(Dynamics,External,Dt);
    // Ground operations and explicit collision fixtures have separate command
    // ownership. A flight begins only after the real launch mount is released.
    if(External.bExternalFlightFixture || External.Phase<ERecoveryPhase::Ascent)
    {State.Phase=External.Phase;return;}
    if(!State.bFlightStarted)
    {
        if(External.Phase!=ERecoveryPhase::Ascent){State.Phase=External.Phase;return;}
        State.bFlightStarted=true;State.Phase=ERecoveryPhase::Ascent;
    }
    ++State.Steps;
    if(Experiment.bReactionJetsDisabled)State.RcsDisabledSeconds+=Dt;
    if(Experiment.FailedEngine>=0)State.EngineFailedSeconds+=Dt;
    if(Experiment.JammedFin>=0)State.FinJammedSeconds+=Dt;
    State.ElapsedS+=Dt;State.MinimumStepS=FMath::Min(State.MinimumStepS,Dt);State.MaximumStepS=FMath::Max(State.MaximumStepS,Dt);
    // Navigation reads the incoming body sample. The command covers the next
    // interval and the mission clock below records that interval's endpoint.
    State.SampleTimeS=State.MissionTimeS;
    if(!State.bResultReady)State.MissionTimeS+=Dt;
    State.PhaseTimeS+=Dt;
    State.Command.EngineCount=0;State.Command.ThrustAccelerationMps2=FVector::ZeroVector;
    State.Command.TargetUpWorld=FVector::UpVector;
    State.Command.TargetAngularVelocityWorldRadS=FVector::ZeroVector;
    if(Dynamics.bWaterContact && State.Phase!=ERecoveryPhase::Aborted)Fail(ERecoveryGuidanceReason::Splashdown);
    if(External.Phase==ERecoveryPhase::Aborted && State.Phase!=ERecoveryPhase::Aborted)
        Fail(ERecoveryGuidanceReason::OperatorAbort);
    if(State.Phase>=ERecoveryPhase::Ascent && State.Phase<=ERecoveryPhase::Capture)
    {
        if(State.MissionTimeS>Config.TimeoutSeconds || (State.Phase>=ERecoveryPhase::LandingBurn && State.Navigation.TiltDeg>70) ||
            State.Navigation.AltitudeM < -3 || Body.OriginM.ContainsNaN())Fail(ERecoveryGuidanceReason::EnvelopeExceeded);
        else {auto Effective=External;Effective.Experiment=Experiment;Guide(Dynamics,Effective,Dt);}
    }
    AuditFrontApproach();
    if(State.Phase==ERecoveryPhase::Captured)
    {
        if((State.Navigation.BasePositionM-State.LatchPositionM).Size()>1. || State.Navigation.TiltDeg>5.)
            Fail(ERecoveryGuidanceReason::SupportLost);
        else if(State.PhaseTimeS>8 && !State.bResultReady)
        {
            State.bResultReady=true;State.bSuccess=State.Navigation.VelocityMps.Size()<.15 && External.SupportContactCount==2;
            State.ResultReason=ERecoveryGuidanceReason::SupportEvaluated;
            if(!State.bFrontIngressVerified || State.MinimumMastFrontMarginM<0 || State.MinimumFrontCorridorMarginM<0)
            {
                State.bSuccess=false;
                State.ResultReason=ERecoveryGuidanceReason::ApproachEnvelopeExceeded;
            }
        }
    }
    State.Command.Phase=State.Phase;State.Command.bContactShutdown=State.bContactShutdown;
    if(State.Phase>=ERecoveryPhase::Captured)
    {State.Command.EngineCount=0;State.Command.ThrustAccelerationMps2=FVector::ZeroVector;}
    State.Command.DelugeDemand=(State.Phase==ERecoveryPhase::Ascent && State.Navigation.AltitudeM<140) ||
        (State.Phase>=ERecoveryPhase::LandingBurn && State.Phase<=ERecoveryPhase::Capture && State.Navigation.AltitudeM<220)?1.:0.;
    if(State.Phase==ERecoveryPhase::Aborted)State.Command.DelugeDemand=External.DelugeDemand;
}
