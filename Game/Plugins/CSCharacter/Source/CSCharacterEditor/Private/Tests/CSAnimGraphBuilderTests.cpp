// The blend space builder validates before it changes anything (issue #135)
// (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.AnimBuilder).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "CSAnimGraphBuilder.h"
#include "UObject/StrongObjectPtr.h"

namespace CSAnimGraphBuilderTests
{
	const TCHAR* Walk = TEXT("/Game/ThirdParty/Quaternius/UAL1/Retargeted/A_Walk_Loop.A_Walk_Loop");
	const TCHAR* Jog = TEXT("/Game/ThirdParty/Quaternius/UAL1/Retargeted/A_Jog_Fwd_Loop.A_Jog_Fwd_Loop");

	FInterpolationParameter& Smoothing(UBlendSpace& BlendSpace)
	{
		FStructProperty* Prop = FindFProperty<FStructProperty>(UBlendSpace::StaticClass(), TEXT("InterpolationParam"));
		return *Prop->ContainerPtrToValuePtr<FInterpolationParameter>(&BlendSpace, 0);
	}

	FCSBlendSample Sample(UAnimSequence* Animation, float Position)
	{
		FCSBlendSample S;
		S.Animation = Animation;
		S.Position = Position;
		return S;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSAnimBuilderBlendSpaceValidatesFirstTest, "CombatSimulator.CS.AnimBuilder.BlendSpaceValidatesFirst",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSAnimBuilderBlendSpaceValidatesFirstTest::RunTest(const FString& Parameters)
{
	using namespace CSAnimGraphBuilderTests;
	UAnimSequence* WalkClip = LoadObject<UAnimSequence>(nullptr, Walk);
	UAnimSequence* JogClip = LoadObject<UAnimSequence>(nullptr, Jog);
	if (!TestNotNull(TEXT("The walk clip exists"), WalkClip) || !TestNotNull(TEXT("The jog clip exists"), JogClip))
	{
		return true;
	}
	TStrongObjectPtr<UBlendSpace1D> BlendSpace(NewObject<UBlendSpace1D>(GetTransientPackage()));
	BlendSpace->SetSkeleton(WalkClip->GetSkeleton());
	Smoothing(*BlendSpace).InterpolationTime = 0.5f;

	FCSAnimBuildResult Result = UCSAnimGraphBuilder::SetBlendSpace1D(BlendSpace.Get(), TEXT("Speed"), 600.f,
		{Sample(WalkClip, 150.f), Sample(JogClip, 400.f)});
	TestTrue(FString::Printf(TEXT("Two good samples build (%s)"), *Result.Message), Result.bSuccess);
	TestEqual(TEXT("Both samples are in"), BlendSpace->GetNumberOfBlendSamples(), 2);
	TestEqual(TEXT("The axis smoothing is off"), Smoothing(*BlendSpace).InterpolationTime, 0.f);

	// Each bad list is refused and leaves the two samples as they were.
	const TArray<TArray<FCSBlendSample>> Bad = {
		{Sample(WalkClip, 100.f), Sample(nullptr, 300.f)},
		{Sample(WalkClip, 100.f), Sample(JogClip, 900.f)},
		{Sample(WalkClip, 200.f), Sample(JogClip, 200.f)},
	};
	const TCHAR* Why[] = {TEXT("a sample with no animation"), TEXT("a sample off the axis"), TEXT("two samples at one position")};
	for (int32 Index = 0; Index < Bad.Num(); ++Index)
	{
		Result = UCSAnimGraphBuilder::SetBlendSpace1D(BlendSpace.Get(), TEXT("Speed"), 600.f, Bad[Index]);
		TestFalse(FString::Printf(TEXT("A list with %s is refused"), Why[Index]), Result.bSuccess);
		TestEqual(FString::Printf(TEXT("And the blend space keeps its two samples (%s)"), Why[Index]), BlendSpace->GetNumberOfBlendSamples(), 2);
		TestEqual(FString::Printf(TEXT("And its walk sample stays at 150 (%s)"), Why[Index]), BlendSpace->GetBlendSample(0).SampleValue.X, 150.0);
	}
	return true;
}

#endif
