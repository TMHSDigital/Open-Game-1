// Physics body state changes on the base character (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.BodyState).
//
// Uses the character's configured mesh and physics asset (FCSTestWorld spawns ACSCharacter, which
// loads them); run Game/Content/Python/import_base_character.py if they are missing.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "CSMovementTuning.h"
#include "CSPhysicsBodyComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "Tests/CSTestWorld.h"
#include "UObject/StrongObjectPtr.h"

namespace CSBodyStateTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

// Issue #133: with the upper body shown as animated (a guard, a strike clip), a stagger shows on the
// struck parts and then hands them back to the pose. The last frame of the stagger used to leave them
// at a little physics blend that nothing rewrote, because the override asked for did not change.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSBodyStaggerEndsOnThePoseTest, "CombatSimulator.CS.BodyState.StaggerEndsOnThePose", CSBodyStateTests::TestFlags)
bool FCSBodyStaggerEndsOnThePoseTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UCSMovementTuning> Tuning(NewObject<UCSMovementTuning>(GetTransientPackage()));
	FCSTestWorld Sim;
	if (!Sim.Init(*this, Tuning.Get()))
	{
		return false;
	}
	UCSPhysicsBodyComponent* Physics = Sim.Character->GetPhysicsBody();
	if (!TestNotNull(TEXT("The character has a physics body component"), Physics)
		|| !TestTrue(TEXT("Its mesh has a physics asset with bodies (run import_base_character.py)"), Physics->HasPhysicsBody()))
	{
		return false;
	}
	USkeletalMeshComponent* Mesh = Sim.Character->GetMesh();

	// Shown as animated, as a held guard does every frame.
	auto Hold = [Physics]() { Physics->SetAnimationOverride(1.f); };
	Hold();
	Sim.Step();

	// A stagger to the head, well under the knockdown threshold.
	const float Change = 0.4f * Tuning->RagdollImpulseThreshold;
	Physics->ApplyImpulseAtBone(TEXT("head"), FVector(-Change * Physics->GetBodyMass(), 0.f, 0.f));
	if (!TestTrue(TEXT("The head shot staggers"), Physics->GetState() == ECSBodyState::Hit))
	{
		return false;
	}

	const float Limit = Tuning->HitHoldSeconds + Tuning->HitRecoverSeconds + 1.f;
	bool bBack = false;
	for (float T = 0.f; T < Limit && !bBack; T += Sim.Dt)
	{
		Hold();
		Sim.Step();
		bBack = Physics->GetState() == ECSBodyState::Normal;
	}
	if (!TestTrue(TEXT("The stagger ends"), bBack))
	{
		return false;
	}
	// A few frames on, the override still asked for at 1.
	for (int32 i = 0; i < 5; ++i)
	{
		Hold();
		Sim.Step();
	}
	for (const FBodyInstance* Body : Mesh->Bodies)
	{
		if (Body && Body->IsValidBodyInstance())
		{
			const FName Bone = Body->BodySetup.IsValid() ? Body->BodySetup->BoneName : NAME_None;
			TestTrue(FString::Printf(TEXT("%s is back on the pose (physics blend %.4f)"), *Bone.ToString(), Body->PhysicsBlendWeight),
				Body->PhysicsBlendWeight <= 0.001f);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
