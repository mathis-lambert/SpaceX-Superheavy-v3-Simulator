#include "Recovery/Flight/RecoveryDispersion.h"
#include "Recovery/Flight/SuperHeavyRecoveryProfile.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRecoveryDispersionTest,"Recovery.Physics.Dispersion",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRecoveryDispersionTest::RunTest(const FString&)
{
    const auto A=FRecoveryDispersion::Draw(7),B=FRecoveryDispersion::Draw(7),C=FRecoveryDispersion::Draw(8);
    TestTrue(TEXT("A seed reproduces its draw"),A.WindDeltaMps==B.WindDeltaMps && A.DryMassScale==B.DryMassScale && A.DragScale==B.DragScale);
    TestFalse(TEXT("Different seeds draw different dispersions"),A.WindDeltaMps==C.WindDeltaMps);
    int32 Invalid=0;double MeanDrag=0;
    for(int32 Seed=1;Seed<=500;++Seed)
    {
        auto* Profile=NewObject<USuperHeavyRecoveryProfile>();
        const auto D=FRecoveryDispersion::Draw(Seed);D.Apply(*Profile);MeanDrag+=D.DragScale/500;
        FString Reason;if(!Profile->Validate(Reason))++Invalid;
        TestEqual(TEXT("Dispersion seeds the navigation sensors"),Profile->NavigationSeed,Seed);
        TestTrue(TEXT("Draws are truncated at three sigma"),FMath::Abs(D.DragScale-1)<=.3+1.e-9 && D.WindDeltaMps.Size()<=12*UE_SQRT_2+1.e-9);
    }
    TestEqual(TEXT("Every dispersed profile remains a valid mission"),Invalid,0);
    TestTrue(TEXT("Draws are centred on the authored profile"),FMath::Abs(MeanDrag-1)<.02);
    return true;
}
#endif
