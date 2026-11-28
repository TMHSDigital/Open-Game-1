// Per-character cost with many characters (issue #49): 30 dummies staggered by repeated hits, then
// all ragdolled, with the time every physics body spends in its tick measured per frame.
// Notes the numbers; asserts only that the run happened, since timings vary by machine.
// (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Perf).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CSTargetDummy.h"
#include "CSPhysicsBodyComponent.h"
#include "CSPlayTestRig.h"

namespace CSPerfTests
{
	using namespace CSPlayRig;

	constexpr int32 Count = 30;
	constexpr double PhaseSeconds = 4.0;

	struct FRun
	{
		int32 Stage = 0;
		double StageStart = 0.0;
		double NextHit = 0.0;
		double TickSeconds = 0.0;
		int64 Ticks = 0;
		int64 Frames = 0;
		int32 MostDown = 0;
		TArray<TWeakObjectPtr<ACSTargetDummy>> Dummies;

		void Begin(double Now)
		{
			StageStart = Now;
			NextHit = Now;
			TickSeconds = UCSPhysicsBodyComponent::TickSecondsTotal;
			Ticks = UCSPhysicsBodyComponent::TickCountTotal;
			Frames = 0;
		}
		/** Milliseconds per frame spent in physics body ticks since Begin, and ticks per frame. */
		FString Report(const TCHAR* Phase) const
		{
			const double Ms = (UCSPhysicsBodyComponent::TickSecondsTotal - TickSeconds) * 1000.0;
			const double PerFrame = Frames > 0 ? Ms / double(Frames) : 0.0;
			const double TicksPerFrame = Frames > 0 ? double(UCSPhysicsBodyComponent::TickCountTotal - Ticks) / double(Frames) : 0.0;
			return FString::Printf(TEXT("%s: %.3f ms per frame in physics body ticks (%.1f ticks per frame, %lld frames)"),
				Phase, PerFrame, TicksPerFrame, Frames);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSPerfThirtyCharactersTest, "CombatSimulator.CS.Perf.ThirtyCharacters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSPerfThirtyCharactersTest::RunTest(const FString& Parameters)
{
	using namespace CSPerfTests;
	StartPlay(this, PlaneMap, 1.f);
	TSharedRef<FRun> Run = MakeShared<FRun>();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Run]()
	{
		UWorld* World = PlayWorld();
		if (!World)
		{
			AddError(TEXT("No play world"));
			return true;
		}
		const double Now = World->GetTimeSeconds();
		++Run->Frames;
		switch (Run->Stage)
		{
		case 0:
		{
			// A 6 x 5 grid, 3 m apart, well away from the player and the map's dummy.
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector At(-1500.f - 300.f * float(Index % 6), -900.f + 300.f * float(Index / 6), 100.f);
				Run->Dummies.Add(World->SpawnActor<ACSTargetDummy>(ACSTargetDummy::StaticClass(), FTransform(At), Params));
			}
			Run->Stage = 1;
			Run->Begin(Now);
			return false;
		}
		case 1:
			if (Now - Run->StageStart < 1.5)
			{
				return false; // settle on their feet
			}
			Run->Stage = 2;
			Run->Begin(Now);
			return false;
		case 2:
		{
			// Standing: the resting cost.
			if (Now - Run->StageStart < PhaseSeconds)
			{
				return false;
			}
			AddInfo(Run->Report(TEXT("Standing")));
			Run->Stage = 3;
			Run->Begin(Now);
			return false;
		}
		case 3:
		{
			// Staggered: a punch-sized hit on each every 0.3 s keeps them all in Hit.
			if (Now >= Run->NextHit)
			{
				Run->NextHit = Now + 0.3;
				for (const TWeakObjectPtr<ACSTargetDummy>& Dummy : Run->Dummies)
				{
					UCSPhysicsBodyComponent* Body = Dummy.IsValid() ? Dummy->GetPhysicsBody() : nullptr;
					if (Body)
					{
						const FVector Chest = Dummy->GetMesh()->GetSocketLocation(TEXT("spine_03"));
						const FVector From = Chest + Dummy->GetActorForwardVector() * 40.f;
						Body->ReceiveContact(nullptr, TEXT("spine_03"), (Chest - From).GetSafeNormal() * 500.f, 6.f, From, Chest, 1.f, true);
					}
				}
			}
			if (Now - Run->StageStart < PhaseSeconds)
			{
				return false;
			}
			int32 InHit = 0;
			for (const TWeakObjectPtr<ACSTargetDummy>& Dummy : Run->Dummies)
			{
				InHit += Dummy.IsValid() && Dummy->GetPhysicsBody() && Dummy->GetPhysicsBody()->GetState() == ECSBodyState::Hit ? 1 : 0;
			}
			AddInfo(Run->Report(TEXT("Staggered")) + FString::Printf(TEXT(", %d of %d in Hit at the end"), InHit, Count));
			TestTrue(TEXT("The hits kept most of them staggered"), InHit >= Count / 2);
			for (const TWeakObjectPtr<ACSTargetDummy>& Dummy : Run->Dummies)
			{
				if (UCSPhysicsBodyComponent* Body = Dummy.IsValid() ? Dummy->GetPhysicsBody() : nullptr)
				{
					Body->EnterRagdoll();
				}
			}
			Run->Stage = 4;
			Run->Begin(Now);
			return false;
		}
		default:
		{
			// Ragdolled: falling, lying settled, then getting up.
			int32 Down = 0;
			for (const TWeakObjectPtr<ACSTargetDummy>& Dummy : Run->Dummies)
			{
				Down += Dummy.IsValid() && Dummy->GetPhysicsBody() && Dummy->GetPhysicsBody()->GetState() == ECSBodyState::Ragdoll ? 1 : 0;
			}
			Run->MostDown = FMath::Max(Run->MostDown, Down);
			if (Now - Run->StageStart < PhaseSeconds)
			{
				return false;
			}
			AddInfo(Run->Report(TEXT("Ragdolled")) + FString::Printf(TEXT(", at most %d of %d down at once"), Run->MostDown, Count));
			TestTrue(TEXT("They were ragdolled"), Run->MostDown >= Count / 2);
			for (const TWeakObjectPtr<ACSTargetDummy>& Dummy : Run->Dummies)
			{
				if (Dummy.IsValid())
				{
					Dummy->Destroy();
				}
			}
			return true;
		}
		}
	}));
	EndPlay();
	return true;
}

#endif
