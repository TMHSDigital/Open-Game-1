#include "CSPlaytestRunner.h"
#include "CSPlaytestLogWatch.h"
#include "CSPlaytestRecorder.h"
#include "CSWeapon.h"
#include "CSWeaponComponent.h"

#include "../CSGameMode.h"
#include "../CSPlayerController.h"
#include "../CSTargetDummy.h"
#include "../CombatSimulator.h"
#include "../Opponent/CSOpponentController.h"
#include "../Run/CSRunDirector.h"
#include "../Run/CSRunSetup.h"
#include "../Run/CSRunStore.h"
#include "../UI/CSWeaponMenuModel.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CSCameraRig.h"
#include "CSDevTools.h"
#include "CSCharacter.h"
#include "CSGuardComponent.h"
#include "CSStaminaComponent.h"
#include "CSHitBall.h"
#include "CSMovementTuning.h"
#include "CSPhysicsBodyComponent.h"
#include "CSStrikeComponent.h"
#include "CSTuningOverrides.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDeviceRedirector.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// ---------------------------------------------------------------- context

ACSCharacter* FCSPlaytestContext::Player() const
{
	return Controller ? Cast<ACSCharacter>(Controller->GetPawn()) : nullptr;
}

ACSTargetDummy* FCSPlaytestContext::Dummy() const
{
	const ACSCharacter* Self = Player();
	ACSTargetDummy* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (TActorIterator<ACSTargetDummy> It(World); It; ++It)
	{
		if (It->IsActorBeingDestroyed())
		{
			continue;
		}
		const double Distance = Self ? FVector::DistSquared(It->GetActorLocation(), Self->GetActorLocation()) : 0.0;
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = *It;
		}
	}
	return Best;
}

void FCSPlaytestContext::Place(const FVector& Location, float Yaw) const
{
	ACSCharacter* Self = Player();
	if (!Self)
	{
		return;
	}
	Self->SetActorLocationAndRotation(Location, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Self->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	if (Controller)
	{
		Controller->SetControlRotation(FRotator(0.f, Yaw, 0.f));
	}
}

void FCSPlaytestContext::PlaceAtDummy(float Distance, float Side, float BodyYawOffset) const
{
	const ACSTargetDummy* Target = Dummy();
	ACSCharacter* Self = Player();
	if (!Target || !Self)
	{
		return;
	}
	const FVector Home = Target->GetActorLocation();
	const FVector Forward = Target->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	FVector At = Home + Forward * Distance + Right * Side;
	At.Z = Self->GetActorLocation().Z;
	const float FaceYaw = float((Home - At).Rotation().Yaw);
	Place(At, FaceYaw);
	// The body may be turned away from the aim; the view stays on the dummy.
	Self->SetActorRotation(FRotator(0.f, FaceYaw + BodyYawOffset, 0.f));
}

void FCSPlaytestContext::AimAtDummy() const
{
	const ACSTargetDummy* Target = Dummy();
	const ACSCharacter* Self = Player();
	if (Target && Self && Controller)
	{
		Controller->SetControlRotation(FRotator(0.f, float((Target->GetActorLocation() - Self->GetActorLocation()).Rotation().Yaw), 0.f));
	}
}

void FCSPlaytestContext::Move(float Forward, float Right) const
{
	ACSCharacter* Self = Player();
	if (!Self || !Controller)
	{
		return;
	}
	const FRotationMatrix Basis(FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f));
	if (!FMath::IsNearlyZero(Forward))
	{
		Self->AddMovementInput(Basis.GetUnitAxis(EAxis::X), Forward);
	}
	if (!FMath::IsNearlyZero(Right))
	{
		Self->AddMovementInput(Basis.GetUnitAxis(EAxis::Y), Right);
	}
}

void FCSPlaytestContext::Note(const FString& Key, const FString& Value) const
{
	if (Runner)
	{
		Runner->GetNotes().Add(Key, Value);
	}
}

void FCSPlaytestContext::Note(const FString& Key, float Value) const
{
	Note(Key, FString::Printf(TEXT("%.1f"), Value));
}

void FCSPlaytestContext::Check(const FString& Name, bool bOk) const
{
	Note(TEXT("check: ") + Name, bOk ? TEXT("ok") : TEXT("FAILED"));
}

// ---------------------------------------------------------------- scenarios

namespace CSPlaytestScenarios
{
	using FCtx = FCSPlaytestContext;

	/** A silent step that starts a run with Dummies dummies Distance ahead and no time limit, and waits for it. */
	FCSPlaytestStep SetUpRun(int32 Dummies, float Distance, bool bFightBack = false, float Windup = 0.7f)
	{
		FCSPlaytestStep Step;
		Step.Seconds = 1.6f;
		Step.Camera = ECSReviewCamera::Player;
		Step.OnStart = [Dummies, Distance, bFightBack, Windup](const FCtx& C)
		{
			if (UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr)
			{
				FCSRunSetup Setup;
				Setup.SetValue(TEXT("Dummies"), float(Dummies));
				Setup.SetValue(TEXT("Distance"), Distance);
				Setup.SetValue(TEXT("Opponents"), bFightBack ? 1.f : 0.f);
				Setup.SetValue(TEXT("OpponentWindup"), Windup);
				Setup.SetValue(TEXT("TimeLimit"), 0.f);
				Setup.SetValue(TEXT("KnockdownGoal"), 0.f);
				FString Reason;
				Director->StartRun(Setup, Reason);
			}
		};
		Step.OnEnd = [](const FCtx& C)
		{
			if (ACSCharacter* Self = C.Player())
			{
				Self->GetCameraRig()->SetView(ECSView::ThirdPerson);
				Self->SetGait(ECSGait::Jog);
			}
		};
		return Step;
	}

	/** Measures the top ground speed of a step into the notes. */
	void TrackSpeed(const FCtx& C, float& Top)
	{
		if (const ACSCharacter* Self = C.Player())
		{
			Top = FMath::Max(Top, float(Self->GetVelocity().Size2D()));
			C.Note(TEXT("top speed cm/s"), Top);
		}
	}

	FCSPlaytestStep Locomotion(const TCHAR* Label, float Seconds, ECSGait Gait, float Forward, ECSReviewCamera Camera = ECSReviewCamera::Side)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Seconds = Seconds;
		Step.Camera = Camera;
		TSharedRef<float> Top = MakeShared<float>(0.f);
		Step.OnStart = [Gait, Top](const FCtx& C)
		{
			*Top = 0.f;
			if (ACSCharacter* Self = C.Player())
			{
				Self->SetGait(Gait);
			}
		};
		Step.OnTick = [Forward, Top](const FCtx& C, float, float)
		{
			C.Move(Forward, 0.f);
			TrackSpeed(C, *Top);
		};
		return Step;
	}

	TArray<FCSPlaytestStep> BuildLocomotion()
	{
		TArray<FCSPlaytestStep> Steps;
		// No dummies: the map's own would put the player in the combat stance.
		Steps.Add(SetUpRun(0, 500.f));
		Steps.Add(Locomotion(TEXT("idle"), 2.5f, ECSGait::Jog, 0.f));
		Steps.Add(Locomotion(TEXT("walk"), 3.5f, ECSGait::Walk, 1.f));
		Steps.Add(Locomotion(TEXT("jog"), 3.5f, ECSGait::Jog, 1.f));
		Steps.Add(Locomotion(TEXT("sprint"), 4.f, ECSGait::Sprint, 1.f));
		Steps.Add(Locomotion(TEXT("stop from a sprint"), 2.f, ECSGait::Jog, 0.f));
		{
			FCSPlaytestStep Step = Locomotion(TEXT("turn around at a jog"), 3.5f, ECSGait::Jog, 1.f);
			Step.OnTick = [](const FCtx& C, float Time, float) { C.Move(Time < 1.2f ? 1.f : -1.f, 0.f); };
			Steps.Add(Step);
		}
		Steps.Add(Locomotion(TEXT("crouch, still"), 2.f, ECSGait::Crouch, 0.f));
		Steps.Add(Locomotion(TEXT("crouch walk"), 3.f, ECSGait::Crouch, 1.f));
		{
			FCSPlaytestStep Step = Locomotion(TEXT("jump in place"), 2.5f, ECSGait::Jog, 0.f);
			Step.OnTick = [](const FCtx& C, float Time, float DeltaTime)
			{
				if (ACSCharacter* Self = C.Player(); Self && Time >= 0.5f && Time - DeltaTime < 0.5f)
				{
					Self->Jump();
				}
				if (ACSCharacter* Self = C.Player(); Self && Time >= 0.8f && Time - DeltaTime < 0.8f)
				{
					Self->StopJumping();
				}
			};
			Steps.Add(Step);
		}
		{
			FCSPlaytestStep Step = Locomotion(TEXT("running jump"), 3.f, ECSGait::Jog, 1.f);
			Step.OnTick = [](const FCtx& C, float Time, float DeltaTime)
			{
				C.Move(1.f, 0.f);
				if (ACSCharacter* Self = C.Player(); Self && Time >= 1.f && Time - DeltaTime < 1.f)
				{
					Self->Jump();
				}
				if (ACSCharacter* Self = C.Player(); Self && Time >= 1.3f && Time - DeltaTime < 1.3f)
				{
					Self->StopJumping();
				}
			};
			Steps.Add(Step);
		}
		Steps.Add(Locomotion(TEXT("jog, the player's camera"), 3.f, ECSGait::Jog, 1.f, ECSReviewCamera::Player));
		{
			FCSPlaytestStep Step = Locomotion(TEXT("jog, first person"), 3.f, ECSGait::Jog, 1.f, ECSReviewCamera::Player);
			Step.OnStart = [](const FCtx& C)
			{
				if (ACSCharacter* Self = C.Player())
				{
					Self->SetGait(ECSGait::Jog);
					Self->GetCameraRig()->SetView(ECSView::FirstPerson);
				}
			};
			Step.OnEnd = [](const FCtx& C)
			{
				if (ACSCharacter* Self = C.Player())
				{
					Self->GetCameraRig()->SetView(ECSView::ThirdPerson);
				}
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	/** Facing the dummy while moving Forward and Right relative to it; notes how far the body is off facing it. */
	FCSPlaytestStep Stance(const TCHAR* Label, float Seconds, float Forward, float Right, ECSReviewCamera Camera = ECSReviewCamera::Side)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Seconds = Seconds;
		Step.Camera = Camera;
		TSharedRef<TArray<float>> Errors = MakeShared<TArray<float>>();
		Step.OnStart = [Errors](const FCtx& C)
		{
			Errors->Reset();
			C.PlaceAtDummy(250.f, 0.f);
			if (ACSCharacter* Self = C.Player())
			{
				Self->SetGait(ECSGait::Jog);
			}
		};
		Step.OnTick = [Forward, Right, Errors](const FCtx& C, float Time, float)
		{
			C.AimAtDummy();
			C.Move(Forward, Right);
			const ACSCharacter* Self = C.Player();
			const ACSTargetDummy* Target = C.Dummy();
			if (Self && Target && Time > 0.6f)
			{
				const float Toward = float((Target->GetActorLocation() - Self->GetActorLocation()).Rotation().Yaw);
				Errors->Add(FMath::Abs(FRotator::NormalizeAxis(float(Self->GetActorRotation().Yaw) - Toward)));
				C.Note(TEXT("combat stance"), Self->IsInCombatStance() ? TEXT("yes") : TEXT("no"));
			}
		};
		Step.OnEnd = [Errors](const FCtx& C)
		{
			if (Errors->IsEmpty())
			{
				return;
			}
			float Sum = 0.f, Max = 0.f;
			for (const float Error : *Errors)
			{
				Sum += Error;
				Max = FMath::Max(Max, Error);
			}
			C.Note(TEXT("facing error mean deg"), Sum / float(Errors->Num()));
			C.Note(TEXT("facing error max deg"), Max);
		};
		return Step;
	}

	TArray<FCSPlaytestStep> BuildStance()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 300.f));
		Steps.Add(Stance(TEXT("walk in, facing the dummy"), 2.f, 0.6f, 0.f));
		Steps.Add(Stance(TEXT("back off, facing the dummy"), 2.5f, -1.f, 0.f));
		Steps.Add(Stance(TEXT("circle right"), 3.f, 0.f, 1.f));
		Steps.Add(Stance(TEXT("circle left"), 3.f, 0.f, -1.f));
		Steps.Add(Stance(TEXT("back off diagonally"), 2.5f, -0.7f, 0.7f));
		Steps.Add(Stance(TEXT("back off, the player's camera"), 2.5f, -1.f, 0.f, ECSReviewCamera::Player));
		return Steps;
	}

	/** Counts the run's punches over a step into the notes (thrown, landed, the dummy's last hit). */
	void NotePunches(const FCtx& C, int32 ThrownBefore, int32 LandedBefore, double StartTime)
	{
		const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr;
		if (!Director)
		{
			return;
		}
		const FCSRunStats& Stats = Director->GetStats();
		const int32 Thrown = Stats.PunchesThrown - ThrownBefore;
		const int32 Landed = Stats.PunchesLanded - LandedBefore;
		C.Note(TEXT("punches"), FString::Printf(TEXT("%d of %d landed"), Landed, Thrown));
		if (const ACSTargetDummy* Target = C.Dummy())
		{
			const FCSContactRecord& Hit = Target->GetPhysicsBody()->GetLastContact();
			if (Hit.Time >= StartTime)
			{
				C.Note(TEXT("last hit"), FString::Printf(TEXT("%.0f cm/s on %s (%s)"), Hit.VelocityChange, *Hit.Bone.ToString(),
					Hit.Result == ECSContactResult::Ragdoll ? TEXT("knockdown") : Hit.Result == ECSContactResult::Stagger ? TEXT("stagger")
					: Hit.Result == ECSContactResult::Blocked ? TEXT("blocked") : TEXT("no effect")));
			}
		}
		if (const ACSCharacter* Self = C.Player())
		{
			const UCSStrikeComponent* Strike = Self->GetStrike();
			C.Note(TEXT("target found"), Strike && Strike->GetTarget() ? TEXT("yes") : TEXT("no"));
			if (Strike)
			{
				// What a miss needs to be explained (Issue #71): how far the last strike's fist got.
				C.Note(TEXT("fist reached cm"), Strike->GetPeakReach());
				C.Note(TEXT("fist peak cm/s"), Strike->GetPeakSpeed());
			}
		}
	}

	/** A punch case: stand at Distance and Side from the dummy (body turned by BodyYaw), then punch at each of the times. */
	FCSPlaytestStep Punch(const TCHAR* Label, float Distance, float Side, float BodyYaw, TArray<float> Times, ECSReviewCamera Camera = ECSReviewCamera::Side,
		bool bFirstPerson = false, float Forward = 0.f)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Camera = Camera;
		Step.Seconds = (Times.IsEmpty() ? 0.f : Times.Last()) + 1.2f;
		struct FCounts { int32 Thrown = 0; int32 Landed = 0; double Start = 0.0; };
		TSharedRef<FCounts> Counts = MakeShared<FCounts>();
		Step.OnStart = [Distance, Side, BodyYaw, bFirstPerson, Counts](const FCtx& C)
		{
			if (const ACSTargetDummy* Target = C.Dummy())
			{
				// A dummy still moving from the last segment's hit is a different target.
				C.Note(TEXT("dummy at start"), StaticEnum<ECSBodyState>()->GetNameStringByValue(int64(Target->GetPhysicsBody()->GetState())));
				C.Note(TEXT("dummy speed at start cm/s"), float(Target->GetMesh()->GetPhysicsLinearVelocity(TEXT("spine_03")).Size()));
			}
			C.PlaceAtDummy(Distance, Side, BodyYaw);
			if (ACSCharacter* Self = C.Player())
			{
				Self->SetGait(ECSGait::Jog);
				Self->GetCameraRig()->SetView(bFirstPerson ? ECSView::FirstPerson : ECSView::ThirdPerson);
			}
			const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr;
			Counts->Thrown = Director ? Director->GetStats().PunchesThrown : 0;
			Counts->Landed = Director ? Director->GetStats().PunchesLanded : 0;
			Counts->Start = C.World->GetTimeSeconds();
		};
		Step.OnTick = [Times, Forward](const FCtx& C, float Time, float DeltaTime)
		{
			if (Times.Num() > 1)
			{
				// A player throwing several punches keeps turning to the opponent as it staggers.
				C.AimAtDummy();
			}
			if (!FMath::IsNearlyZero(Forward) && Time < (Times.IsEmpty() ? 0.f : Times[0]) + 0.1f)
			{
				C.Move(Forward, 0.f);
			}
			for (const float At : Times)
			{
				if (Time >= At && Time - DeltaTime < At)
				{
					if (ACSCharacter* Self = C.Player())
					{
						// One punch: the straight, the punch as tuned (the attack key would open with a
						// jab, which is too short to step in from far). Several: the attack key, one-twos.
						if (Times.Num() > 1)
						{
							Self->Attack();
						}
						else
						{
							Self->StrikeWith(ECSStrikeMove::Straight);
						}
					}
				}
			}
		};
		Step.OnEnd = [Counts](const FCtx& C)
		{
			NotePunches(C, Counts->Thrown, Counts->Landed, Counts->Start);
			if (ACSCharacter* Self = C.Player())
			{
				Self->GetCameraRig()->SetView(ECSView::ThirdPerson);
			}
		};
		return Step;
	}

	TArray<FCSPlaytestStep> BuildPunch()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 250.f));
		Steps.Add(Punch(TEXT("punch from 70 cm"), 70.f, 0.f, 0.f, {0.6f}));
		Steps.Add(Punch(TEXT("punch from 100 cm"), 100.f, 0.f, 0.f, {0.6f}));
		Steps.Add(Punch(TEXT("punch from 150 cm: steps in"), 150.f, 0.f, 0.f, {0.6f}));
		Steps.Add(Punch(TEXT("punch, target 35 cm to the side"), 80.f, 35.f, 0.f, {0.6f}));
		Steps.Add(Punch(TEXT("punch with the body turned 90 degrees"), 80.f, 0.f, 90.f, {0.3f}));
		Steps.Add(Punch(TEXT("punch, the player's camera"), 80.f, 0.f, 0.f, {0.6f}, ECSReviewCamera::Player));
		Steps.Add(Punch(TEXT("punch, first person"), 80.f, 0.f, 0.f, {0.6f}, ECSReviewCamera::Player, true));
		Steps.Add(Punch(TEXT("four punches in a row"), 80.f, 0.f, 0.f, {0.5f, 1.05f, 1.6f, 2.15f}));
		Steps.Add(Punch(TEXT("jog in and punch"), 320.f, 0.f, 0.f, {0.65f}, ECSReviewCamera::Side, false, 1.f));
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("the run ends: the results open a moment later");
			Step.Seconds = 3.f;
			Step.Camera = ECSReviewCamera::Player;
			TSharedRef<double> OpenedAt = MakeShared<double>(-1.0);
			TSharedRef<double> EndedAt = MakeShared<double>(0.0);
			Step.OnStart = [OpenedAt, EndedAt](const FCtx& C)
			{
				*OpenedAt = -1.0;
				// The world's clock, not the wall clock: with a fixed time step a frame takes as long as
				// the machine needs, and the delay that matters is the game's.
				*EndedAt = C.World ? C.World->GetRealTimeSeconds() : 0.0;
				if (UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr)
				{
					Director->EndRun(ECSRunEnd::Manual);
				}
			};
			Step.OnTick = [OpenedAt, EndedAt](const FCtx& C, float Time, float)
			{
				const ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller);
				if (PC && C.World && PC->IsPauseScreenOpen() && *OpenedAt < 0.0)
				{
					*OpenedAt = C.World->GetRealTimeSeconds() - *EndedAt;
					C.Note(TEXT("results opened after s"), float(*OpenedAt));
				}
			};
			Step.OnEnd = [](const FCtx& C)
			{
				if (ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller))
				{
					PC->SetPauseScreenOpen(false);
				}
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	/** What the player does against an opponent in a fight step. */
	/** Block: the high guard (its punches meet the forearms); BlockBody: the body guard, crouched (decision 0026). */
	enum class EDefend : uint8 { Stand, Block, BlockBody, Dodge, Trade };

	/** The run's counts at the start of a fight step, to note what happened during it. */
	struct FFightCounts
	{
		int32 Theirs = 0, TheirsLanded = 0, TheirsBlocked = 0, Mine = 0, MineLanded = 0, Dodges = 0;
		/** The player's guard count of hits it took a share of at the height it does not cover. */
		int32 UnderGuard = 0;
		/** Their strikes' closest approach to the player's chest, cm, and the strike point's height then over the player's pelvis. */
		float Closest = TNumericLimits<float>::Max();
		float ClosestAbovePelvis = 0.f;
		/** The player's lowest stamina share during the step: a guard that ran dry lets punches through. */
		float LowestStamina = 1.f;
		void Take(const FCSRunStats& S)
		{
			Closest = TNumericLimits<float>::Max();
			ClosestAbovePelvis = 0.f;
			LowestStamina = 1.f;
			Theirs = S.OpponentPunches;
			TheirsLanded = S.OpponentPunchesLanded;
			TheirsBlocked = S.OpponentPunchesBlocked;
			Mine = S.PunchesThrown;
			MineLanded = S.PunchesLanded;
			Dodges = S.Dodges;
		}
	};

	/** The opponent's controller, when the dummy fights. */
	const ACSOpponentController* Opponent(const FCtx& C)
	{
		const ACSTargetDummy* Target = C.Dummy();
		return Target ? Cast<ACSOpponentController>(Target->GetController()) : nullptr;
	}

	/**
	 * A fight step: the player stands Distance from a dummy that fights back and, facing it, does
	 * what Defend says: nothing, holds the high guard or the body guard (crouched), dodges back late in each wind-up, or blocks and
	 * punches back while the opponent recovers.
	 */
	FCSPlaytestStep Fight(const TCHAR* Label, float Seconds, EDefend Defend, ECSReviewCamera Camera = ECSReviewCamera::Side)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Seconds = Seconds;
		Step.Camera = Camera;
		TSharedRef<FFightCounts> Before = MakeShared<FFightCounts>();
		Step.OnStart = [Before, Defend](const FCtx& C)
		{
			C.PlaceAtDummy(300.f, 0.f);
			// A punch it was throwing at where the player stood before is not part of this segment.
			if (const ACSTargetDummy* Target = C.Dummy())
			{
				if (ACSOpponentController* Brain = Cast<ACSOpponentController>(Target->GetController()))
				{
					Brain->Restart();
				}
			}
			if (ACSCharacter* Self = C.Player())
			{
				// The body guard is the block held crouched (decision 0026).
				Self->SetGait(Defend == EDefend::BlockBody ? ECSGait::Crouch : ECSGait::Jog);
			}
			const ACSCharacter* Player = C.Player();
			Before->UnderGuard = Player && Player->GetGuard() ? Player->GetGuard()->GetUnderGuardCount() : 0;
			if (const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr)
			{
				Before->Take(Director->GetStats());
			}
		};
		Step.OnTick = [Defend, Before](const FCtx& C, float Time, float DeltaTime)
		{
			ACSCharacter* Self = C.Player();
			if (Self && Self->GetStamina())
			{
				Before->LowestStamina = FMath::Min(Before->LowestStamina, Self->GetStamina()->GetShare());
			}
			UCSGuardComponent* Guard = Self ? Self->GetGuard() : nullptr;
			const ACSTargetDummy* Target = C.Dummy();
			if (!Self || !Guard || !Target)
			{
				return;
			}
			C.AimAtDummy();
			const UCSStrikeComponent* Theirs = Target->GetStrike();
			if (Theirs && Theirs->GetPhase() == ECSStrikePhase::Strike && Self->GetMesh())
			{
				const FVector Fist = Theirs->GetFistLocation();
				const float Gap = float(FVector::Dist(Fist, Self->GetMesh()->GetSocketLocation(TEXT("spine_03"))));
				if (Gap < Before->Closest)
				{
					Before->Closest = Gap;
					Before->ClosestAbovePelvis = float(Fist.Z - Self->GetMesh()->GetSocketLocation(TEXT("pelvis")).Z);
				}
			}
			switch (Defend)
			{
			case EDefend::Block:
			case EDefend::BlockBody:
				Guard->SetBlockHeld(true);
				break;
			case EDefend::Dodge:
				// Late in the tell, as a player who has learned it would: a step back as the fist comes.
				if (Theirs && Theirs->GetPhase() == ECSStrikePhase::Windup
					&& Theirs->GetPhaseSeconds() >= Theirs->GetWindupSeconds() - 0.2f)
				{
					Self->DodgeStep();
				}
				break;
			case EDefend::Trade:
			{
				// Guard up, and punch back while it recovers from its own punches, when it is near.
				const ACSOpponentController* Brain = Opponent(C);
				const bool bOpening = Brain && Brain->GetOpponentState() == ECSOpponentState::Recover
					&& FVector::Dist2D(Self->GetActorLocation(), Target->GetActorLocation()) < 200.f;
				Guard->SetBlockHeld(!bOpening);
				if (bOpening)
				{
					Self->Attack();
				}
				break;
			}
			default:
				break;
			}
		};
		Step.OnEnd = [Before, Defend](const FCtx& C)
		{
			const bool bHasStamina = Before->LowestStamina > 0.05f;
			int32 UnderGuard = 0;
			if (ACSCharacter* Self = C.Player(); Self && Self->GetGuard())
			{
				UnderGuard = Self->GetGuard()->GetUnderGuardCount() - Before->UnderGuard;
				Self->GetGuard()->SetBlockHeld(false);
				Self->SetGait(ECSGait::Jog);
			}
			const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr;
			if (!Director)
			{
				return;
			}
			const FCSRunStats& S = Director->GetStats();
			const int32 Thrown = S.OpponentPunches - Before->Theirs;
			const int32 Landed = S.OpponentPunchesLanded - Before->TheirsLanded;
			const int32 Blocked = S.OpponentPunchesBlocked - Before->TheirsBlocked;
			C.Note(TEXT("their punches"), FString::Printf(TEXT("%d thrown, %d landed, %d blocked, %d missed"), Thrown, Landed, Blocked,
				FMath::Max(0, Thrown - Landed - Blocked)));
			C.Note(TEXT("dodges"), float(S.Dodges - Before->Dodges));
			C.Note(TEXT("punches"), FString::Printf(TEXT("%d of %d landed"), S.PunchesLanded - Before->MineLanded, S.PunchesThrown - Before->Mine));
			C.Check(TEXT("the opponent attacked"), Thrown > 0);
			if (Defend == EDefend::Block || Defend == EDefend::BlockBody)
			{
				C.Note(TEXT("under the guard"), float(UnderGuard));
			}
			if (Before->Closest < TNumericLimits<float>::Max())
			{
				C.Note(TEXT("their closest strike to the chest cm"), Before->Closest);
				C.Note(TEXT("its height over the pelvis cm"), Before->ClosestAbovePelvis);
			}
			if (Defend == EDefend::Dodge && bHasStamina)
			{
				C.Check(TEXT("none of their punches landed"), Landed == 0);
			}
			if ((Defend == EDefend::Block || Defend == EDefend::BlockBody) && bHasStamina)
			{
				// A strike under the guard's height lands, reduced (decision 0026); nothing gets past it untouched.
				C.Check(TEXT("every strike that landed went under the guard, reduced"), Landed <= UnderGuard);
			}
		};
		return Step;
	}

	/** One strike of each move at the dummy, from Distance: notes whether it landed and how big the hit was. */
	FCSPlaytestStep Move(ECSStrikeMove Strike, float Distance)
	{
		FCSPlaytestStep Step;
		Step.Label = FString::Printf(TEXT("%s from %d cm"), *FCSStrikeMoveData::Describe(Strike), FMath::RoundToInt(Distance));
		Step.Seconds = 2.2f;
		Step.Camera = ECSReviewCamera::Side;
		struct FCounts { int32 Thrown = 0; int32 Landed = 0; double Start = 0.0; };
		TSharedRef<FCounts> Counts = MakeShared<FCounts>();
		Step.OnStart = [Distance, Counts](const FCtx& C)
		{
			C.PlaceAtDummy(Distance, 0.f);
			if (ACSCharacter* Self = C.Player(); Self && Self->GetStamina())
			{
				Self->GetStamina()->Refill();
			}
			const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr;
			Counts->Thrown = Director ? Director->GetStats().PunchesThrown : 0;
			Counts->Landed = Director ? Director->GetStats().PunchesLanded : 0;
			Counts->Start = C.World->GetTimeSeconds();
		};
		Step.OnTick = [Strike](const FCtx& C, float Time, float DeltaTime)
		{
			if (Time >= 0.5f && Time - DeltaTime < 0.5f)
			{
				if (ACSCharacter* Self = C.Player())
				{
					Self->StrikeWith(Strike);
				}
			}
		};
		Step.OnEnd = [Counts](const FCtx& C)
		{
			NotePunches(C, Counts->Thrown, Counts->Landed, Counts->Start);
		};
		return Step;
	}

	TArray<FCSPlaytestStep> BuildMoves()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 250.f));
		Steps.Add(Move(ECSStrikeMove::Jab, 80.f));
		Steps.Add(Move(ECSStrikeMove::Straight, 80.f));
		Steps.Add(Move(ECSStrikeMove::HookLeft, 75.f));
		Steps.Add(Move(ECSStrikeMove::HookRight, 75.f));
		Steps.Add(Move(ECSStrikeMove::Kick, 100.f));
		Steps.Add(Move(ECSStrikeMove::Kick, 150.f));
		{
			// The attack key as a player presses it: twice quickly is a one-two; moving sideways, a hook.
			FCSPlaytestStep Step;
			Step.Label = TEXT("the attack key: a one-two, then a hook moving right");
			Step.Seconds = 3.f;
			Step.Camera = ECSReviewCamera::Side;
			TSharedRef<TArray<FString>> Thrown = MakeShared<TArray<FString>>();
			Step.OnStart = [Thrown](const FCtx& C)
			{
				Thrown->Reset();
				C.PlaceAtDummy(80.f, 0.f);
			};
			Step.OnTick = [Thrown](const FCtx& C, float Time, float DeltaTime)
			{
				ACSCharacter* Self = C.Player();
				if (!Self)
				{
					return;
				}
				C.AimAtDummy();
				const bool bHookTime = Time >= 1.9f && Time < 2.2f;
				if (bHookTime)
				{
					C.Move(0.f, 1.f);
				}
				for (const float At : {0.3f, 0.95f, 2.0f})
				{
					if (Time >= At && Time - DeltaTime < At && Self->Attack())
					{
						Thrown->Add(FCSStrikeMoveData::Describe(Self->GetStrike()->GetMove()));
					}
				}
			};
			Step.OnEnd = [Thrown](const FCtx& C)
			{
				C.Note(TEXT("thrown"), FString::Join(*Thrown, TEXT(", ")));
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	/** The first blunt weapon (decision 0029): swings, a knockdown, putting it away, a swap from the floor, a drop. */
	TArray<FCSPlaytestStep> BuildWeapon()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 250.f));
		auto Held = [](const FCtx& C) -> FString
		{
			const ACSCharacter* Self = C.Player();
			const ACSWeapon* W = Self && Self->GetWeapons() ? Self->GetWeapons()->GetWeapon() : nullptr;
			if (!W)
			{
				return TEXT("none");
			}
			return W->GetData().DisplayName.ToString() + (W->GetState() == ECSWeaponState::Held ? TEXT(" (in hand)") : TEXT(" (put away)"));
		};
		auto Swings = [](const TCHAR* Label, float Seconds, TArray<float> At, ECSReviewCamera Camera, float Dilation)
		{
			FCSPlaytestStep Step;
			Step.Label = Label;
			Step.Seconds = Seconds;
			Step.Camera = Camera;
			Step.TimeDilation = Dilation;
			TSharedRef<TArray<FString>> Thrown = MakeShared<TArray<FString>>();
			TSharedRef<int32> Landed = MakeShared<int32>(0);
			Step.OnStart = [Thrown, Landed](const FCtx& C)
			{
				Thrown->Reset();
				*Landed = 0;
				ACSCharacter* Self = C.Player();
				if (Self && Self->GetWeapons() && !Self->GetWeapons()->GetWeapon())
				{
					UCSRunDirector::GiveWeapon(Self, 1);
				}
				if (Self && Self->GetStamina())
				{
					Self->GetStamina()->Refill();
				}
				C.PlaceAtDummy(90.f, 0.f);
			};
			Step.OnTick = [Thrown, Landed, At](const FCtx& C, float Time, float DeltaTime)
			{
				ACSCharacter* Self = C.Player();
				if (!Self)
				{
					return;
				}
				C.AimAtDummy();
				for (const float T : At)
				{
					if (Time >= T && Time - DeltaTime < T && Self->Attack())
					{
						Thrown->Add(FCSStrikeMoveData::Describe(Self->GetStrike()->GetMove()));
					}
				}
				if (Self->GetStrike()->HasLanded() && Self->GetStrike()->GetPhase() == ECSStrikePhase::Recover && Thrown->Num() > *Landed)
				{
					*Landed = Thrown->Num();
				}
			};
			Step.OnEnd = [Thrown, Landed](const FCtx& C)
			{
				C.Note(TEXT("thrown"), FString::Join(*Thrown, TEXT(", ")));
				const ACSTargetDummy* Dummy = C.Dummy();
				C.Note(TEXT("dummy"), Dummy && Dummy->IsRagdolled() ? TEXT("down") : TEXT("standing"));
			};
			return Step;
		};
		Steps.Add(Swings(TEXT("a pipe in hand: forehand, then backhand (slow motion)"), 2.4f, {0.3f, 0.9f}, ECSReviewCamera::Front, 0.5f));
		Steps.Add(Swings(TEXT("forehand and backhand from the side"), 2.5f, {0.3f, 0.95f}, ECSReviewCamera::Side, 1.f));
		Steps.Add(Swings(TEXT("four swings at a standing dummy"), 4.f, {0.3f, 0.95f, 2.0f, 2.65f}, ECSReviewCamera::Side, 1.f));
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("put the pipe away (E), then a jab");
			Step.Seconds = 3.f;
			Step.Camera = ECSReviewCamera::Side;
			TSharedRef<FString> Move = MakeShared<FString>();
			Step.OnStart = [](const FCtx& C)
			{
				C.Mode->ResetPlayground();
			};
			Step.OnTick = [Move, Held](const FCtx& C, float Time, float DeltaTime)
			{
				ACSCharacter* Self = C.Player();
				if (!Self || C.Mode->IsResetPending())
				{
					return;
				}
				if (Time >= 0.8f && Time - DeltaTime < 0.8f)
				{
					UCSRunDirector::GiveWeapon(Self, 1);
					C.PlaceAtDummy(80.f, 0.f);
				}
				if (Time >= 1.3f && Time - DeltaTime < 1.3f)
				{
					C.Check(TEXT("put away"), Self->GetWeapons()->ToggleDraw());
					C.Note(TEXT("carried"), Held(C));
				}
				if (Time >= 2.0f && Time - DeltaTime < 2.0f && Self->Attack())
				{
					*Move = FCSStrikeMoveData::Describe(Self->GetStrike()->GetMove());
				}
			};
			Step.OnEnd = [Move](const FCtx& C)
			{
				C.Note(TEXT("put away, the attack key threw"), *Move);
				C.Check(TEXT("a jab with the weapon put away"), *Move == TEXT("jab"));
			};
			Steps.Add(Step);
		}
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("pick up a hammer from the floor (E): the pipe is dropped for it");
			Step.Seconds = 3.f;
			Step.Camera = ECSReviewCamera::Front;
			TSharedRef<TWeakObjectPtr<ACSWeapon>> Hammer = MakeShared<TWeakObjectPtr<ACSWeapon>>();
			Step.OnStart = [Hammer](const FCtx& C)
			{
				ACSCharacter* Self = C.Player();
				if (!Self)
				{
					return;
				}
				Self->GetWeapons()->ToggleDraw();
				const FVector At = Self->GetActorLocation() + Self->GetActorForwardVector() * 70.f - FVector(0.f, 0.f, 70.f);
				*Hammer = ACSWeapon::Spawn(C.World, *FCSWeaponData::Find(TEXT("hammer")), FTransform(At));
			};
			Step.OnTick = [Held](const FCtx& C, float Time, float DeltaTime)
			{
				ACSCharacter* Self = C.Player();
				if (Self && Time >= 1.0f && Time - DeltaTime < 1.0f)
				{
					C.Check(TEXT("picked up"), Self->GetWeapons()->Interact());
					C.Note(TEXT("carried"), Held(C));
				}
			};
			Step.OnEnd = [Hammer](const FCtx& C)
			{
				const ACSCharacter* Self = C.Player();
				C.Check(TEXT("the hammer is in hand"), Self && Self->GetWeapons()->GetHeldWeapon() == Hammer->Get());
			};
			Steps.Add(Step);
		}
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("drop the hammer (G)");
			Step.Seconds = 2.f;
			Step.Camera = ECSReviewCamera::Front;
			Step.OnTick = [Held](const FCtx& C, float Time, float DeltaTime)
			{
				ACSCharacter* Self = C.Player();
				if (Self && Time >= 0.5f && Time - DeltaTime < 0.5f)
				{
					C.Check(TEXT("dropped"), Self->GetWeapons()->Drop());
					C.Note(TEXT("carried"), Held(C));
				}
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	TArray<FCSPlaytestStep> BuildStamina()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 250.f));
		{
			// Straights as fast as they go: the first ones are full, the last ones tired.
			FCSPlaytestStep Step;
			Step.Label = TEXT("straights as fast as they go: stamina runs out");
			Step.Seconds = 7.f;
			Step.Camera = ECSReviewCamera::Side;
			struct FTrack { TArray<float> Speeds; int32 Tired = 0; float Lowest = 1.f; int32 Last = 0; };
			TSharedRef<FTrack> Track = MakeShared<FTrack>();
			Step.OnStart = [Track](const FCtx& C)
			{
				*Track = FTrack();
				C.PlaceAtDummy(80.f, 0.f);
				if (ACSCharacter* Self = C.Player(); Self && Self->GetStamina())
				{
					Self->GetStamina()->Refill();
					Track->Last = Self->GetStrike()->GetStrikeCount();
				}
			};
			Step.OnTick = [Track](const FCtx& C, float Time, float)
			{
				ACSCharacter* Self = C.Player();
				UCSStrikeComponent* Strike = Self ? Self->GetStrike() : nullptr;
				if (!Strike)
				{
					return;
				}
				C.AimAtDummy();
				if (Strike->GetPhase() == ECSStrikePhase::None)
				{
					if (Strike->GetStrikeCount() > Track->Last)
					{
						Track->Speeds.Add(Strike->GetPeakSpeed());
						Track->Last = Strike->GetStrikeCount();
					}
					if (Self->StrikeWith(ECSStrikeMove::Straight))
					{
						Track->Tired += Strike->WasTired() ? 1 : 0;
					}
				}
				Track->Lowest = FMath::Min(Track->Lowest, Self->GetStamina()->GetShare());
			};
			Step.OnEnd = [Track](const FCtx& C)
			{
				C.Note(TEXT("straights"), float(Track->Speeds.Num()));
				C.Note(TEXT("thrown tired"), float(Track->Tired));
				C.Check(TEXT("stamina ran out and strikes were thrown tired"), Track->Tired > 0);
				C.Note(TEXT("lowest stamina share"), Track->Lowest);
				if (Track->Speeds.Num() >= 4)
				{
					C.Note(TEXT("first two fist speed"), (Track->Speeds[0] + Track->Speeds[1]) * 0.5f);
					C.Note(TEXT("last two fist speed"), (Track->Speeds.Last() + Track->Speeds.Last(1)) * 0.5f);
				}
			};
			Steps.Add(Step);
		}
		{
			// Out of stamina the guard will not come up.
			FCSPlaytestStep Step;
			Step.Label = TEXT("out of stamina: the guard will not come up");
			Step.Seconds = 1.5f;
			Step.Camera = ECSReviewCamera::Side;
			Step.OnStart = [](const FCtx& C)
			{
				if (ACSCharacter* Self = C.Player(); Self && Self->GetGuard() && Self->GetStamina())
				{
					Self->GetStamina()->SetRegenScale(0.f);
					Self->GetStamina()->SetCurrent(0.f);
					Self->GetGuard()->SetBlockHeld(true);
				}
			};
			Step.OnEnd = [](const FCtx& C)
			{
				if (ACSCharacter* Self = C.Player(); Self && Self->GetGuard() && Self->GetStamina())
				{
					C.Note(TEXT("guard up"), Self->GetGuard()->IsGuardUp() ? TEXT("yes") : TEXT("no"));
					C.Check(TEXT("the guard stays down with no stamina"), !Self->GetGuard()->IsGuardUp());
					Self->GetGuard()->SetBlockHeld(false);
					Self->GetStamina()->SetRegenScale(1.f);
				}
			};
			Steps.Add(Step);
		}
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("rest: stamina comes back");
			Step.Seconds = 4.f;
			Step.Camera = ECSReviewCamera::Player;
			TSharedRef<float> Before = MakeShared<float>(0.f);
			Step.OnStart = [Before](const FCtx& C)
			{
				if (const ACSCharacter* Self = C.Player(); Self && Self->GetStamina())
				{
					*Before = Self->GetStamina()->GetShare();
				}
			};
			Step.OnEnd = [Before](const FCtx& C)
			{
				C.Note(TEXT("stamina share before"), *Before);
				if (const ACSCharacter* Self = C.Player(); Self && Self->GetStamina())
				{
					C.Note(TEXT("stamina share after"), Self->GetStamina()->GetShare());
					C.Check(TEXT("stamina came back"), Self->GetStamina()->GetShare() > *Before + 0.5f);
				}
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	TArray<FCSPlaytestStep> BuildFight()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 350.f, true, 0.7f));
		Steps.Add(Fight(TEXT("it closes in and punches; the player stands"), 8.f, EDefend::Stand));
		Steps.Add(Fight(TEXT("the player holds the block"), 8.f, EDefend::Block));
		// Crouched: it kicks instead of punching over the player (issue #88).
		Steps.Add(Fight(TEXT("the player holds the body guard, crouched"), 8.f, EDefend::BlockBody));
		Steps.Add(Fight(TEXT("the player dodges back on the tell"), 8.f, EDefend::Dodge));
		Steps.Add(Fight(TEXT("block, and punch back while it recovers"), 10.f, EDefend::Trade));
		Steps.Add(Fight(TEXT("blocking, the player's camera"), 6.f, EDefend::Block, ECSReviewCamera::Player));
		{
			// Out of stamina the guard drops: the same block, with nothing left to hold it.
			FCSPlaytestStep Step = Fight(TEXT("blocking with no stamina: the guard gives way"), 8.f, EDefend::Block);
			const TFunction<void(const FCtx&)> Start = Step.OnStart;
			Step.OnStart = [Start](const FCtx& C)
			{
				Start(C);
				if (ACSCharacter* Self = C.Player(); Self && Self->GetStamina())
				{
					Self->GetStamina()->SetRegenScale(0.f);
					Self->GetStamina()->SetCurrent(0.f);
				}
			};
			const TFunction<void(const FCtx&)> End = Step.OnEnd;
			Step.OnEnd = [End](const FCtx& C)
			{
				if (ACSCharacter* Self = C.Player(); Self && Self->GetStamina())
				{
					C.Note(TEXT("guard was up"), Self->GetGuard() && Self->GetGuard()->IsGuardUp() ? TEXT("yes") : TEXT("no"));
					Self->GetStamina()->SetRegenScale(1.f);
					Self->GetStamina()->Refill();
				}
				End(C);
			};
			Steps.Add(Step);
		}
		{
			// It must not hit a player who is down.
			FCSPlaytestStep Step;
			Step.Label = TEXT("the player is down: it waits");
			Step.Seconds = 6.f;
			Step.Camera = ECSReviewCamera::Side;
			TSharedRef<FFightCounts> Before = MakeShared<FFightCounts>();
			TSharedRef<bool> bWaited = MakeShared<bool>(false);
			// Its punches that landed while the player was down; -1 until the player is back up.
			TSharedRef<int32> LandedWhileDown = MakeShared<int32>(-1);
			Step.OnStart = [Before, bWaited, LandedWhileDown](const FCtx& C)
			{
				*bWaited = false;
				*LandedWhileDown = -1;
				C.PlaceAtDummy(200.f, 0.f);
				if (ACSCharacter* Self = C.Player())
				{
					Self->SetRagdolled(true);
				}
				if (const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr)
				{
					Before->Take(Director->GetStats());
				}
			};
			Step.OnTick = [Before, bWaited, LandedWhileDown](const FCtx& C, float Time, float)
			{
				ACSCharacter* Self = C.Player();
				const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr;
				const UCSPhysicsBodyComponent* Body = Self ? Self->GetPhysicsBody() : nullptr;
				if (Director && Body && Time >= 2.5f && *LandedWhileDown < 0 && !Self->IsRagdolled() && Body->GetState() == ECSBodyState::Normal)
				{
					// Back on its feet: from here on it is a fair target again.
					*LandedWhileDown = Director->GetStats().OpponentPunchesLanded - Before->TheirsLanded;
				}
				const ACSOpponentController* Brain = Opponent(C);
				if (Brain && Brain->GetOpponentState() == ECSOpponentState::Wait)
				{
					*bWaited = true;
				}
				if (Self && Self->IsRagdolled() && Time >= 2.5f)
				{
					Self->SetRagdolled(false);
				}
			};
			Step.OnEnd = [Before, bWaited, LandedWhileDown](const FCtx& C)
			{
				C.Note(TEXT("it waited"), *bWaited ? TEXT("yes") : TEXT("no"));
				const UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr;
				const int32 Landed = *LandedWhileDown >= 0 ? *LandedWhileDown
					: Director ? Director->GetStats().OpponentPunchesLanded - Before->TheirsLanded : 0;
				C.Note(TEXT("their punches landed while down"), float(Landed));
				C.Note(TEXT("back up"), *LandedWhileDown >= 0 ? TEXT("yes") : TEXT("no"));
				C.Check(TEXT("it waited while the player was down"), *bWaited && Landed == 0);
			};
			Steps.Add(Step);
		}
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("the run ends: it stops");
			Step.Seconds = 2.5f;
			Step.Camera = ECSReviewCamera::Side;
			Step.OnStart = [](const FCtx& C)
			{
				if (UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr)
				{
					Director->EndRun(ECSRunEnd::Manual);
				}
			};
			Step.OnEnd = [](const FCtx& C)
			{
				const ACSOpponentController* Brain = Opponent(C);
				C.Note(TEXT("it stopped"), !Brain || Brain->GetOpponentState() == ECSOpponentState::Idle ? TEXT("yes") : TEXT("no"));
				C.Check(TEXT("it stopped when the run ended"), !Brain || Brain->GetOpponentState() == ECSOpponentState::Idle);
				if (ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller))
				{
					PC->SetPauseScreenOpen(false);
				}
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	/** Watches a character's body through a step: whether it went down and when it was back up. */
	void CheckDownAndUp(const FCtx& C, const TPair<float, float>& DownUp)
	{
		C.Check(TEXT("went down"), DownUp.Key >= 0.f);
		C.Check(TEXT("got back up"), DownUp.Value >= 0.f);
	}

	void WatchBody(const FCtx& C, const ACSCharacter* Who, float Time, TSharedRef<TPair<float, float>> DownUp)
	{
		const UCSPhysicsBodyComponent* Physics = Who ? Who->GetPhysicsBody() : nullptr;
		if (!Physics)
		{
			return;
		}
		const ECSBodyState State = Physics->GetState();
		if (State == ECSBodyState::Ragdoll && DownUp->Key < 0.f)
		{
			DownUp->Key = Time;
			C.Note(TEXT("down at s"), Time);
		}
		if (DownUp->Key >= 0.f && DownUp->Value < 0.f && State == ECSBodyState::Normal)
		{
			DownUp->Value = Time;
			C.Note(TEXT("back up at s"), Time);
		}
	}

	TArray<FCSPlaytestStep> BuildKnockdown()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 300.f));
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("a heavy ball knocks the dummy down; it gets up");
			Step.Seconds = 7.f;
			Step.Camera = ECSReviewCamera::SideOfDummy;
			TSharedRef<TPair<float, float>> DownUp = MakeShared<TPair<float, float>>(-1.f, -1.f);
			Step.OnStart = [DownUp](const FCtx& C)
			{
				*DownUp = TPair<float, float>(-1.f, -1.f);
				C.PlaceAtDummy(300.f, 0.f);
			};
			Step.OnTick = [DownUp](const FCtx& C, float Time, float DeltaTime)
			{
				ACSCharacter* Self = C.Player();
				const ACSTargetDummy* Target = C.Dummy();
				if (Self && Target && Time >= 0.6f && Time - DeltaTime < 0.6f)
				{
					const FVector From = Self->GetActorLocation() + FVector(0.f, 0.f, 40.f);
					const FVector Chest = Target->GetMesh()->GetSocketLocation(TEXT("spine_03"));
					const FVector Along = (Chest - From).GetSafeNormal();
					// Just over the knockdown threshold: the dummy goes down where it stands instead of flying off.
					ACSHitBall::Throw(C.World, Self, From + Along * 80.f, Along, 25.f, 2200.f);
				}
				WatchBody(C, Target, Time, DownUp);
			};
			Step.OnEnd = [DownUp](const FCtx& C) { CheckDownAndUp(C, *DownUp); };
			Steps.Add(Step);
		}
		auto KnockPlayer = [](const TCHAR* Label, ECSReviewCamera Camera)
		{
			FCSPlaytestStep Step;
			Step.Label = Label;
			Step.Seconds = 6.f;
			Step.Camera = Camera;
			TSharedRef<TPair<float, float>> DownUp = MakeShared<TPair<float, float>>(-1.f, -1.f);
			Step.OnStart = [DownUp](const FCtx& C)
			{
				*DownUp = TPair<float, float>(-1.f, -1.f);
				C.PlaceAtDummy(450.f, 0.f);
			};
			Step.OnTick = [DownUp](const FCtx& C, float Time, float DeltaTime)
			{
				ACSCharacter* Self = C.Player();
				if (Self && Time >= 0.5f && Time - DeltaTime < 0.5f)
				{
					// A shove in the back, well over the knockdown threshold: the body falls forward.
					UCSPhysicsBodyComponent* Physics = Self->GetPhysicsBody();
					const float Size = Self->GetActiveTuning().RagdollImpulseThreshold * 1.6f;
					Physics->ApplyImpulseAtBone(TEXT("spine_03"), Self->GetActorForwardVector() * Size * Physics->GetBodyMass());
				}
				WatchBody(C, Self, Time, DownUp);
			};
			Step.OnEnd = [DownUp](const FCtx& C) { CheckDownAndUp(C, *DownUp); };
			return Step;
		};
		Steps.Add(KnockPlayer(TEXT("the player is knocked down and gets up"), ECSReviewCamera::Side));
		Steps.Add(KnockPlayer(TEXT("the player is knocked down: from the front"), ECSReviewCamera::Front));
		Steps.Add(KnockPlayer(TEXT("the player is knocked down: the player's camera"), ECSReviewCamera::Player));
		return Steps;
	}

	// ------------------------------------------------------------ gym (L_MovementGym only)

	/** Whether the gym's course is in this world (the scenario plays only on L_MovementGym). */
	bool OnGymMap(const FCtx& C)
	{
		for (TActorIterator<AActor> It(C.World); It; ++It)
		{
			if (It->ActorHasTag(TEXT("Ramp15")))
			{
				return true;
			}
		}
		return false;
	}

	/** The player's feet height, cm (the floor is at 0). */
	float FeetZ(const ACSCharacter& Self)
	{
		return float(Self.GetActorLocation().Z - Self.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}

	/**
	 * A lane of the gym (create_movement_maps.py): the player starts at x -150 on lane Y, facing +X,
	 * and moves forward at Gait for Seconds (jumping every JumpEvery s when on the ground, 0 for none).
	 * Notes the highest the feet got, where the player ended, the fastest fall and whether it went down.
	 */
	/** What a gym lane must show: the feet at least MinTop and at most MaxTop cm up (negative: no
	 * bound), and the character going down (1), staying up (0) or either (-1). */
	struct FGymExpect
	{
		float MinTop = -1.f;
		float MaxTop = -1.f;
		int32 Down = 0;
	};

	FCSPlaytestStep GymLane(const TCHAR* Label, float Y, float Seconds, ECSGait Gait, FGymExpect Expect, float JumpEvery = 0.f, ECSReviewCamera Camera = ECSReviewCamera::Side)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Seconds = Seconds;
		Step.Camera = Camera;
		struct FTrack { float Top = 0.f; float Fall = 0.f; float LastJump = -10.f; bool bOk = true; };
		TSharedRef<FTrack> Track = MakeShared<FTrack>();
		TSharedRef<TPair<float, float>> DownUp = MakeShared<TPair<float, float>>(-1.f, -1.f);
		Step.OnStart = [Y, Gait, Track, DownUp](const FCtx& C)
		{
			*Track = FTrack();
			*DownUp = TPair<float, float>(-1.f, -1.f);
			ACSCharacter* Self = C.Player();
			Track->bOk = Self && OnGymMap(C);
			if (!Track->bOk)
			{
				C.Note(TEXT("skipped"), TEXT("not on L_MovementGym"));
				return;
			}
			C.Place(FVector(-150.f, Y, Self->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f), 0.f);
			Self->SetGait(Gait);
		};
		Step.OnTick = [JumpEvery, Track, DownUp](const FCtx& C, float Time, float)
		{
			ACSCharacter* Self = C.Player();
			if (!Track->bOk || !Self)
			{
				return;
			}
			if (!Self->IsRagdolled())
			{
				C.Move(1.f, 0.f);
			}
			const UCharacterMovementComponent* Move = Self->GetCharacterMovement();
			if (JumpEvery > 0.f && Move->IsMovingOnGround() && Time > 0.4f && Time - Track->LastJump >= JumpEvery)
			{
				Self->Jump();
				Track->LastJump = Time;
			}
			else if (Time - Track->LastJump > 0.3f)
			{
				Self->StopJumping();
			}
			Track->Top = FMath::Max(Track->Top, FeetZ(*Self));
			if (Move->IsFalling())
			{
				Track->Fall = FMath::Max(Track->Fall, float(-Move->Velocity.Z));
			}
			C.Note(TEXT("highest feet cm"), Track->Top);
			C.Note(TEXT("fastest fall cm/s"), Track->Fall);
			C.Note(TEXT("ended at x cm"), float(Self->GetActorLocation().X));
			C.Note(TEXT("ended at height cm"), FeetZ(*Self));
			WatchBody(C, Self, Time, DownUp);
		};
		Step.OnEnd = [Track, DownUp, Expect](const FCtx& C)
		{
			if (ACSCharacter* Self = C.Player())
			{
				Self->StopJumping();
			}
			C.Check(TEXT("on the gym map"), Track->bOk);
			if (!Track->bOk)
			{
				return;
			}
			if (Expect.MinTop >= 0.f)
			{
				C.Check(FString::Printf(TEXT("the feet got at least %.0f cm up"), Expect.MinTop), Track->Top >= Expect.MinTop);
			}
			if (Expect.MaxTop >= 0.f)
			{
				C.Check(FString::Printf(TEXT("the feet stayed below %.0f cm"), Expect.MaxTop), Track->Top <= Expect.MaxTop);
			}
			if (Expect.Down == 1)
			{
				CheckDownAndUp(C, *DownUp);
			}
			else if (Expect.Down == 0)
			{
				C.Check(TEXT("stayed on its feet"), DownUp->Key < 0.f);
			}
		};
		return Step;
	}

	TArray<FCSPlaytestStep> BuildGym()
	{
		TArray<FCSPlaytestStep> Steps;
		// Lanes and heights from Game/Content/Python/create_movement_maps.py.
		Steps.Add(GymLane(TEXT("gym: ramp 15 degrees"), 700.f, 3.5f, ECSGait::Jog, {190.f}));
		Steps.Add(GymLane(TEXT("gym: ramp 30 degrees"), 1200.f, 3.5f, ECSGait::Jog, {190.f}));
		Steps.Add(GymLane(TEXT("gym: ramp 44 degrees, the steepest walkable"), 1700.f, 3.5f, ECSGait::Jog, {190.f}));
		Steps.Add(GymLane(TEXT("gym: ramp 50 degrees, too steep"), 2200.f, 3.5f, ECSGait::Jog, {-1.f, 50.f}));
		Steps.Add(GymLane(TEXT("gym: stairs, 15 cm steps"), 2900.f, 3.f, ECSGait::Jog, {110.f}));
		Steps.Add(GymLane(TEXT("gym: stairs, 25 cm steps"), 3400.f, 3.f, ECSGait::Jog, {110.f}));
		Steps.Add(GymLane(TEXT("gym: stairs, 40 cm steps"), 3900.f, 3.f, ECSGait::Jog, {110.f}));
		Steps.Add(GymLane(TEXT("gym: gaps, sprinting and jumping"), 4600.f, 6.f, ECSGait::Sprint, {90.f, -1.f, -1}, 0.75f));
		{
			// Through the middle of the 100 cm box (y -600 to -500): the body runs into it, rather than
			// past it with only a swinging arm to brush it (the guard is held near the gym's dummy at y -450).
			FCSPlaytestStep Step = GymLane(TEXT("gym: physics boxes, jogging through"), -550.f, 4.f, ECSGait::Jog, {});
			TSharedRef<TMap<TWeakObjectPtr<AActor>, FVector>> Starts = MakeShared<TMap<TWeakObjectPtr<AActor>, FVector>>();
			const auto Lane = Step.OnStart;
			Step.OnStart = [Lane, Starts](const FCtx& C)
			{
				Lane(C);
				Starts->Reset();
				for (TActorIterator<AActor> It(C.World); It; ++It)
				{
					if (It->ActorHasTag(TEXT("PhysicsBox")))
					{
						Starts->Add(*It, It->GetActorLocation());
					}
				}
				C.Place(FVector(300.f, -550.f, C.Player() ? C.Player()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f : 100.f), 0.f);
			};
			const auto Tick = Step.OnTick;
			Step.OnTick = [Tick, Starts](const FCtx& C, float Time, float DeltaTime)
			{
				Tick(C, Time, DeltaTime);
				int32 Moved = 0;
				float Most = 0.f;
				for (const TPair<TWeakObjectPtr<AActor>, FVector>& Box : *Starts)
				{
					if (const AActor* Actor = Box.Key.Get())
					{
						const float Off = float(FVector::Dist(Actor->GetActorLocation(), Box.Value));
						Moved += Off > 10.f ? 1 : 0;
						Most = FMath::Max(Most, Off);
					}
				}
				C.Note(TEXT("boxes moved"), FString::Printf(TEXT("%d of %d"), Moved, Starts->Num()));
				C.Note(TEXT("furthest box moved cm"), Most);
				// Noted every tick: the value at the end of the step is the one kept.
				C.Check(TEXT("running into the boxes moved one"), Moved > 0);
				// A push shoves a box along; it never throws one across the map (#78).
				C.Check(TEXT("no box was thrown more than 5 m"), Most <= 500.f);
			};
			Steps.Add(Step);
		}
		Steps.Add(GymLane(TEXT("gym: off a 2 m ledge"), 6000.f, 6.f, ECSGait::Jog, {190.f}));
		Steps.Add(GymLane(TEXT("gym: off a 6 m ledge (knocks down)"), 7800.f, 10.f, ECSGait::Jog, {590.f, -1.f, 1}));
		return Steps;
	}

	// ------------------------------------------------------------ screens (any map)

	/** The pause screen open on Tab for Seconds (the runner ticks while the game is paused). */
	FCSPlaytestStep PauseTab(const TCHAR* Label, ECSPauseTab Tab, float Seconds)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Seconds = Seconds;
		Step.Camera = ECSReviewCamera::Player;
		Step.OnStart = [Tab](const FCtx& C)
		{
			if (ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller))
			{
				PC->OpenPauseScreenOnTab(Tab);
			}
		};
		Step.OnEnd = [](const FCtx& C)
		{
			const ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller);
			C.Check(TEXT("the pause screen is open"), PC && PC->IsPauseScreenOpen());
			C.Check(TEXT("the game is paused"), C.World && C.World->IsPaused());
		};
		return Step;
	}

	TArray<FCSPlaytestStep> BuildScreens()
	{
		TArray<FCSPlaytestStep> Steps;
		// A short run that ends, so the Run tab has results and a run in its history. Waits out the
		// results delay: the results open the pause screen by themselves, and would open it again
		// after the scenario closed it.
		Steps.Add(SetUpRun(1, 250.f));
		{
			FCSPlaytestStep Step;
			Step.Seconds = 3.5f;
			Step.OnStart = [](const FCtx& C)
			{
				if (UCSRunDirector* Director = C.Mode ? C.Mode->GetRunDirector() : nullptr)
				{
					Director->EndRun(ECSRunEnd::Manual);
				}
			};
			Steps.Add(Step);
		}
		Steps.Add(PauseTab(TEXT("pause screen: Run tab (results and run history)"), ECSPauseTab::Run, 3.5f));
		Steps.Add(PauseTab(TEXT("pause screen: Settings tab"), ECSPauseTab::Settings, 2.5f));
		Steps.Add(PauseTab(TEXT("pause screen: Tuning tab"), ECSPauseTab::Tuning, 2.5f));
		Steps.Add(PauseTab(TEXT("pause screen: Keys tab"), ECSPauseTab::Keys, 2.5f));
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("pause screen closed: the game runs again");
			Step.Seconds = 2.f;
			Step.Camera = ECSReviewCamera::Player;
			Step.OnStart = [](const FCtx& C)
			{
				if (ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller))
				{
					PC->SetPauseScreenOpen(false);
				}
			};
			Step.OnEnd = [](const FCtx& C)
			{
				const ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller);
				C.Check(TEXT("the pause screen is closed"), PC && !PC->IsPauseScreenOpen());
				C.Check(TEXT("the game runs"), C.World && !C.World->IsPaused());
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	// ------------------------------------------------------------ weaponmenu: the weapon spawn menu (decision 0030)

	TArray<FCSPlaytestStep> BuildWeaponMenu()
	{
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 250.f));
		auto Pick = [](const TCHAR* Label, ECSWeaponMenuTarget Target, ECSWeaponMenuAction Action, FName Id, const TCHAR* CheckName)
		{
			FCSPlaytestStep Step;
			Step.Label = Label;
			Step.Seconds = 2.5f;
			Step.Camera = ECSReviewCamera::Player;
			Step.OnStart = [Target, Action, Id, CheckName](const FCtx& C)
			{
				ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller);
				if (PC && !PC->IsWeaponMenuOpen())
				{
					PC->SetWeaponMenuOpen(true);
				}
				ACSCharacter* Self = C.Player();
				for (const FCSWeaponMenuRow& Row : FCSWeaponMenuModel::Rows())
				{
					const FCSWeaponData* Data = FCSWeaponData::FromChoice(Row.Choice);
					if (Row.Target == Target && Row.Action == Action && (Id.IsNone() || (Data && Data->Id == Id)))
					{
						C.Check(CheckName, FCSWeaponMenuModel::Apply(Row, Self, FCSWeaponMenuModel::FindOpponent(Self)));
						break;
					}
				}
				C.Check(TEXT("the menu is open and the game runs"), PC && PC->IsWeaponMenuOpen() && C.World && !C.World->IsPaused());
			};
			return Step;
		};
		Steps.Add(Pick(TEXT("weapon menu: a crowbar into the hand"), ECSWeaponMenuTarget::Player, ECSWeaponMenuAction::Give, TEXT("crowbar"), TEXT("the crowbar is in hand")));
		Steps.Add(Pick(TEXT("weapon menu: the opponent gets a nail bat"), ECSWeaponMenuTarget::Opponent, ECSWeaponMenuAction::Give, TEXT("nail_bat"), TEXT("the opponent holds the bat")));
		Steps.Add(Pick(TEXT("weapon menu: a hammer swaps for the crowbar"), ECSWeaponMenuTarget::Player, ECSWeaponMenuAction::Give, TEXT("hammer"), TEXT("the hammer is in hand")));
		{
			FCSPlaytestStep Step;
			Step.Label = TEXT("weapon menu closed: armed, from the side");
			Step.Seconds = 2.5f;
			Step.Camera = ECSReviewCamera::Side;
			Step.OnStart = [](const FCtx& C)
			{
				if (ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller))
				{
					PC->SetWeaponMenuOpen(false);
				}
			};
			Step.OnEnd = [](const FCtx& C)
			{
				const ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller);
				C.Check(TEXT("the menu is closed"), PC && !PC->IsWeaponMenuOpen());
			};
			Steps.Add(Step);
		}
		return Steps;
	}

	// ------------------------------------------------------------ motion (any map): which layer makes the look

	/** How a motion step shows the body: as shipped, arms held at full motor strength, or the animation alone. */
	enum class EMotionLayer : uint8 { Shipped, FullArms, AnimationOnly };

	/** Sets the arms' share of the motor strength for this player (empty Values: back to the asset's). */
	void SetLimbStrength(const FCtx& C, float Scale)
	{
		ACSCharacter* Self = C.Player();
		UCSDevTools* DevTools = Self ? Self->GetDevTools() : nullptr;
		if (!DevTools)
		{
			return;
		}
		FCSTuningOverrides Overrides;
		if (Scale >= 0.f)
		{
			Overrides.Values.Add(TEXT("NormalLimbStrengthScale"), Scale);
		}
		FString Reason;
		DevTools->SetOverrides(Overrides, false, Reason);
	}

	/** Gait at Forward for Seconds, shown through Layer, from Camera. */
	FCSPlaytestStep Motion(const TCHAR* Label, float Seconds, ECSGait Gait, float Forward, EMotionLayer Layer, ECSReviewCamera Camera = ECSReviewCamera::Side)
	{
		FCSPlaytestStep Step = Locomotion(Label, Seconds, Gait, Forward, Camera);
		const auto Start = Step.OnStart;
		Step.OnStart = [Start, Layer](const FCtx& C)
		{
			Start(C);
			SetLimbStrength(C, Layer == EMotionLayer::FullArms ? 1.f : -1.f);
		};
		const auto Tick = Step.OnTick;
		Step.OnTick = [Tick, Layer](const FCtx& C, float Time, float DeltaTime)
		{
			Tick(C, Time, DeltaTime);
			if (Layer == EMotionLayer::AnimationOnly)
			{
				// The bodies still simulate; the mesh shows the animated pose alone.
				if (ACSCharacter* Self = C.Player())
				{
					Self->GetMesh()->SetAllBodiesBelowPhysicsBlendWeight(TEXT("spine_01"), 0.f, false, true);
				}
			}
		};
		Step.OnEnd = [Layer](const FCtx& C)
		{
			if (Layer == EMotionLayer::FullArms)
			{
				SetLimbStrength(C, -1.f);
			}
			if (ACSCharacter* Self = C.Player(); Self && Layer == EMotionLayer::AnimationOnly)
			{
				Self->GetMesh()->SetAllBodiesBelowPhysicsBlendWeight(TEXT("spine_01"), 1.f, false, true);
			}
		};
		return Step;
	}

	TArray<FCSPlaytestStep> BuildMotion()
	{
		TArray<FCSPlaytestStep> Steps;
		// No dummies: the map's own would put the player in the combat stance.
		Steps.Add(SetUpRun(0, 500.f));
		struct FGaitCase { const TCHAR* Name; ECSGait Gait; };
		for (const FGaitCase& Case : {FGaitCase{TEXT("walk"), ECSGait::Walk}, FGaitCase{TEXT("jog"), ECSGait::Jog}, FGaitCase{TEXT("sprint"), ECSGait::Sprint}})
		{
			// Each gait three ways, so the difference between frames is the layer.
			Steps.Add(Motion(*FString::Printf(TEXT("%s, as shipped"), Case.Name), 3.f, Case.Gait, 1.f, EMotionLayer::Shipped));
			Steps.Add(Motion(*FString::Printf(TEXT("%s, arms at full motor strength"), Case.Name), 3.f, Case.Gait, 1.f, EMotionLayer::FullArms));
			Steps.Add(Motion(*FString::Printf(TEXT("%s, the animation alone"), Case.Name), 3.f, Case.Gait, 1.f, EMotionLayer::AnimationOnly));
		}
		Steps.Add(Motion(TEXT("idle, as shipped, from the front"), 2.5f, ECSGait::Jog, 0.f, EMotionLayer::Shipped, ECSReviewCamera::Front));
		Steps.Add(Motion(TEXT("idle, the animation alone, from the front"), 2.5f, ECSGait::Jog, 0.f, EMotionLayer::AnimationOnly, ECSReviewCamera::Front));
		return Steps;
	}

	// ------------------------------------------------------------ body (any map)

	/** The player's own view in first person with the view pitched Pitch degrees, moving Forward. */
	FCSPlaytestStep FirstPersonLook(const TCHAR* Label, float Seconds, float Pitch, float Forward)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Seconds = Seconds;
		Step.Camera = ECSReviewCamera::Player;
		Step.OnStart = [](const FCtx& C)
		{
			if (ACSCharacter* Self = C.Player())
			{
				Self->SetGait(ECSGait::Walk);
				Self->GetCameraRig()->SetView(ECSView::FirstPerson);
			}
		};
		Step.OnTick = [Pitch, Forward](const FCtx& C, float, float)
		{
			if (C.Controller)
			{
				const FRotator View = C.Controller->GetControlRotation();
				C.Controller->SetControlRotation(FRotator(Pitch, View.Yaw, 0.f));
			}
			if (!FMath::IsNearlyZero(Forward))
			{
				C.Move(Forward, 0.f);
			}
		};
		Step.OnEnd = [](const FCtx& C)
		{
			if (ACSCharacter* Self = C.Player())
			{
				Self->GetCameraRig()->SetView(ECSView::ThirdPerson);
			}
			if (C.Controller)
			{
				C.Controller->SetControlRotation(FRotator(0.f, C.Controller->GetControlRotation().Yaw, 0.f));
			}
		};
		return Step;
	}

	/** Holding the guard (arms up in front of the head) for Seconds, from Camera. */
	FCSPlaytestStep GuardHeld(const TCHAR* Label, float Seconds, ECSReviewCamera Camera)
	{
		FCSPlaytestStep Step;
		Step.Label = Label;
		Step.Seconds = Seconds;
		Step.Camera = Camera;
		Step.OnTick = [](const FCtx& C, float Time, float)
		{
			if (ACSCharacter* Self = C.Player())
			{
				if (UCSGuardComponent* Guard = Self->GetGuard())
				{
					Guard->SetBlockHeld(Time > 0.3f);
				}
			}
		};
		Step.OnEnd = [](const FCtx& C)
		{
			if (ACSCharacter* Self = C.Player())
			{
				if (UCSGuardComponent* Guard = Self->GetGuard())
				{
					Guard->SetBlockHeld(false);
				}
			}
		};
		return Step;
	}

	/** One strike at the dummy in slow motion, for looking at the animation frame by frame. */
	FCSPlaytestStep SlowStrike(ECSStrikeMove Strike, float Distance, ECSReviewCamera Camera)
	{
		FCSPlaytestStep Step = Move(Strike, Distance);
		Step.Label = FString::Printf(TEXT("%s, slow, %s"), *FCSStrikeMoveData::Describe(Strike), Camera == ECSReviewCamera::Side ? TEXT("side") : TEXT("quarter"));
		Step.Camera = Camera;
		Step.TimeDilation = 0.3f;
		Step.Seconds = 1.8f;
		return Step;
	}

	TArray<FCSPlaytestStep> BuildStrikes()
	{
		// The strikes as animation (decision 0025): each one in slow motion from the side and from in
		// front, at the range it is thrown from, and the guard and the block held.
		TArray<FCSPlaytestStep> Steps;
		Steps.Add(SetUpRun(1, 250.f));
		const TPair<ECSStrikeMove, float> Moves[] = {
			{ECSStrikeMove::Jab, 80.f}, {ECSStrikeMove::Straight, 80.f}, {ECSStrikeMove::HookLeft, 70.f},
			{ECSStrikeMove::HookRight, 70.f}, {ECSStrikeMove::Kick, 100.f}};
		for (const TPair<ECSStrikeMove, float>& M : Moves)
		{
			Steps.Add(SlowStrike(M.Key, M.Value, ECSReviewCamera::Side));
			Steps.Add(SlowStrike(M.Key, M.Value, ECSReviewCamera::Quarter));
		}
		Steps.Add(GuardHeld(TEXT("guard, quarter"), 2.f, ECSReviewCamera::Quarter));
		return Steps;
	}

	TArray<FCSPlaytestStep> BuildBody()
	{
		TArray<FCSPlaytestStep> Steps;
		// No dummies, so nothing turns the player into the combat stance.
		Steps.Add(SetUpRun(0, 500.f));
		// Milestone 2 gaps (#57): hands in view looking down, the first-person shadow's head, the shoulder.
		Steps.Add(FirstPersonLook(TEXT("first person, idle, looking steeply down"), 3.f, -80.f, 0.f));
		Steps.Add(FirstPersonLook(TEXT("first person, walking, looking steeply down"), 3.f, -80.f, 1.f));
		Steps.Add(FirstPersonLook(TEXT("first person, idle, looking at the floor ahead (own shadow)"), 3.f, -35.f, 0.f));
		Steps.Add(FirstPersonLook(TEXT("first person, walking, looking at the floor ahead (own shadow)"), 3.f, -35.f, 1.f));
		Steps.Add(GuardHeld(TEXT("guard up, from the front (shoulders)"), 2.5f, ECSReviewCamera::Front));
		Steps.Add(GuardHeld(TEXT("guard up, from the side (shoulders)"), 2.5f, ECSReviewCamera::Side));
		{
			FCSPlaytestStep Step = Locomotion(TEXT("jump, from the front (arms)"), 2.5f, ECSGait::Jog, 0.f, ECSReviewCamera::Front);
			Step.OnTick = [](const FCtx& C, float Time, float DeltaTime)
			{
				if (ACSCharacter* Self = C.Player(); Self && Time >= 0.5f && Time - DeltaTime < 0.5f)
				{
					Self->Jump();
				}
				if (ACSCharacter* Self = C.Player(); Self && Time >= 0.8f && Time - DeltaTime < 0.8f)
				{
					Self->StopJumping();
				}
			};
			Steps.Add(Step);
		}
		return Steps;
	}
}

// ---------------------------------------------------------------- runner

UCSPlaytestRunner::UCSPlaytestRunner()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Before the characters, so the movement asked for is used this frame.
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	// A step may open the pause screen (the results of a run); the script must go on past it.
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

namespace CSPlaytestScenarios
{
	/**
	 * logcheck: a failed ensure, an error and one of the game's warnings, all of which the play-test
	 * must list and fail on (tools/ue/playtest.ps1 exits 2), and a warning from another category,
	 * which it must not collect (issue #145). Not in "all".
	 */
	TArray<FCSPlaytestStep> BuildLogCheck()
	{
		FCSPlaytestStep Step;
		Step.Label = TEXT("Log check: an ensure, an error and a warning that must fail the play-test");
		Step.Seconds = 1.f;
		Step.Camera = ECSReviewCamera::Player;
		Step.OnStart = [](const FCSPlaytestContext& C)
		{
			ensureAlwaysMsgf(false, TEXT("CSPlaytest logcheck: a planted ensure"));
			UE_LOG(LogCombatSimulator, Error, TEXT("CSPlaytest logcheck: a planted error"));
			UE_LOG(LogCombatSimulator, Warning, TEXT("CSPlaytest logcheck: a planted warning"));
			UE_LOG(LogTemp, Warning, TEXT("CSPlaytest logcheck: a warning from another category, not collected"));
			C.Note(TEXT("planted"), TEXT("1 ensure, 1 error, 1 game warning"));
		};
		return {Step};
	}
}

TArray<FString> UCSPlaytestRunner::ScenarioNames()
{
	return {TEXT("locomotion"), TEXT("stance"), TEXT("punch"), TEXT("knockdown"), TEXT("fight"), TEXT("moves"), TEXT("stamina"), TEXT("body"), TEXT("screens"), TEXT("motion"), TEXT("strikes"), TEXT("weapon"), TEXT("weaponmenu")};
}

TArray<FCSPlaytestStep> UCSPlaytestRunner::BuildScenario(const FString& Name)
{
	using namespace CSPlaytestScenarios;
	if (Name == TEXT("locomotion")) { return BuildLocomotion(); }
	if (Name == TEXT("stance")) { return BuildStance(); }
	if (Name == TEXT("punch")) { return BuildPunch(); }
	if (Name == TEXT("knockdown")) { return BuildKnockdown(); }
	if (Name == TEXT("fight")) { return BuildFight(); }
	if (Name == TEXT("moves")) { return BuildMoves(); }
	if (Name == TEXT("stamina")) { return BuildStamina(); }
	if (Name == TEXT("weapon")) { return BuildWeapon(); }
	if (Name == TEXT("weaponmenu")) { return BuildWeaponMenu(); }
	if (Name == TEXT("body")) { return BuildBody(); }
	if (Name == TEXT("screens")) { return BuildScreens(); }
	if (Name == TEXT("motion")) { return BuildMotion(); }
	if (Name == TEXT("strikes")) { return BuildStrikes(); }
	if (Name == TEXT("gym")) { return BuildGym(); }
	if (Name == TEXT("logcheck")) { return BuildLogCheck(); }
	return {};
}

TArray<FString> UCSPlaytestRunner::ParseScenarios(const FString& Value, TArray<FString>& OutUnknown)
{
	TArray<FString> Out;
	TArray<FString> Parts;
	Value.ParseIntoArray(Parts, TEXT(","), true);
	const TArray<FString> Known = ScenarioNames();
	for (FString Part : Parts)
	{
		Part = Part.TrimStartAndEnd().ToLower();
		if (Part == TEXT("all"))
		{
			for (const FString& Name : Known)
			{
				Out.AddUnique(Name);
			}
		}
		else if (Known.Contains(Part) || MapScenarioNames().Contains(Part) || SelfCheckScenarioNames().Contains(Part))
		{
			Out.AddUnique(Part);
		}
		else if (!Part.IsEmpty())
		{
			OutUnknown.Add(Part);
		}
	}
	return Out;
}

FString UCSPlaytestRunner::MakeEventLine(const FString& Event, int32 Index, const FString& Label, const TMap<FString, FString>& Data, double RealSeconds, double RecordSeconds)
{
	// JSON strings: only the backslash, the quote and control characters are escaped (FString's
	// own escaping also escapes the apostrophe, which JSON does not allow).
	auto Quote = [](const FString& Text)
	{
		FString Out = TEXT("\"");
		for (const TCHAR Char : Text)
		{
			switch (Char)
			{
			case TEXT('\\'): Out += TEXT("\\\\"); break;
			case TEXT('"'): Out += TEXT("\\\""); break;
			case TEXT('\n'): Out += TEXT("\\n"); break;
			case TEXT('\r'): Out += TEXT("\\r"); break;
			case TEXT('\t'): Out += TEXT("\\t"); break;
			default:
				if (Char < 0x20)
				{
					Out += FString::Printf(TEXT("\\u%04x"), int32(Char));
				}
				else
				{
					Out.AppendChar(Char);
				}
			}
		}
		return Out + TEXT("\"");
	};
	FString Line = FString::Printf(TEXT("{\"event\":%s,\"utc_ms\":%lld,\"t\":%.3f"), *Quote(Event),
		int64(FDateTime::UtcNow().ToUnixTimestampDecimal() * 1000.0), RealSeconds);
	if (RecordSeconds >= 0.0)
	{
		Line += FString::Printf(TEXT(",\"rec_s\":%.4f"), RecordSeconds);
	}
	if (Index >= 0)
	{
		Line += FString::Printf(TEXT(",\"index\":%d"), Index);
	}
	if (!Label.IsEmpty())
	{
		Line += TEXT(",\"label\":") + Quote(Label);
	}
	if (!Data.IsEmpty())
	{
		TArray<FString> Fields;
		for (const TPair<FString, FString>& Pair : Data)
		{
			Fields.Add(Quote(Pair.Key) + TEXT(":") + Quote(Pair.Value));
		}
		Line += TEXT(",\"data\":{") + FString::Join(Fields, TEXT(",")) + TEXT("}");
	}
	return Line + TEXT("}");
}

void UCSPlaytestRunner::BeginPlay()
{
	Super::BeginPlay();
	FString Value;
	// Not stopping at a comma: the value is a comma-separated list of scenarios.
	if (!FParse::Value(FCommandLine::Get(), TEXT("CSPlaytest="), Value, false))
	{
		SetComponentTickEnabled(false);
		return;
	}
	TArray<FString> Unknown;
	const TArray<FString> Scenarios = ParseScenarios(Value, Unknown);
	for (const FString& Name : Unknown)
	{
		UE_LOG(LogCombatSimulator, Warning, TEXT("UCSPlaytestRunner: no scenario %s (there are: %s)"), *Name, *FString::Join(ScenarioNames(), TEXT(", ")));
	}
	// A play-test's runs are not the player's: nothing it plays is written to the run setup or the
	// run history on this machine (a packaged play-test shares its saved files with the Steam copy).
	UCSRunStore::bUseFile = false;
	FString Path;
	if (!FParse::Value(FCommandLine::Get(), TEXT("CSPlaytestLog="), Path, false))
	{
		Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Playtest"), TEXT("events.jsonl"));
	}
	FParse::Value(FCommandLine::Get(), TEXT("CSPlaytestRecord="), RecordDir, false);
	Begin(Scenarios, Path, true);
}

void UCSPlaytestRunner::Begin(const TArray<FString>& Scenarios, const FString& InLogPath, bool bInQuitWhenDone)
{
	Steps.Reset();
	for (const FString& Name : Scenarios)
	{
		TArray<FCSPlaytestStep> More = BuildScenario(Name);
		if (!More.IsEmpty())
		{
			// A heading step, so the log and the review say where each scenario starts.
			FCSPlaytestStep Heading;
			Heading.Seconds = 0.f;
			Heading.Camera = ECSReviewCamera::Player;
			Heading.OnStart = [Name](const FCSPlaytestContext& C) { C.Note(TEXT("scenario"), Name); };
			Steps.Add(Heading);
			Steps.Append(More);
		}
	}
	LogPath = InLogPath;
	bQuitWhenDone = bInQuitWhenDone;
	LogLines.Reset();
	StepIndex = INDEX_NONE;
	SegmentIndex = 0;
	WarmupSeconds = 2.f;
	StartRealSeconds = FPlatformTime::Seconds();
	if (!LogPath.IsEmpty())
	{
		IFileManager::Get().Delete(*LogPath, false, true, true);
	}
	bRunning = !Steps.IsEmpty();
	SetComponentTickEnabled(bRunning);
	if (!bRunning)
	{
		UE_LOG(LogCombatSimulator, Warning, TEXT("UCSPlaytestRunner: nothing to play"));
		Finish();
		return;
	}
	// A second Begin replaces the first: its HUD binding and camera go first, or both would stay (issue #106).
	AHUD::OnHUDPostRender.Remove(HudHandle);
	HudHandle.Reset();
	if (ReviewCamera)
	{
		ReviewCamera->Destroy();
		ReviewCamera = nullptr;
	}
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		ReviewCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
		if (ReviewCamera)
		{
			ReviewCamera->GetCameraComponent()->SetFieldOfView(70.f);
			ReviewCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		}
	}
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UCSPlaytestRunner::DrawLabel);
	// Motion blur smears limbs in a recording and hides what is being reviewed.
	// Put back in EndPlay, so a play-test in the editor does not leave it off for the session.
	if (IConsoleVariable* MotionBlur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		if (!MotionBlurBefore.IsSet())
		{
			MotionBlurBefore = MotionBlur->GetInt();
		}
		MotionBlur->Set(0, ECVF_SetByCode);
	}
	// The game records itself from here when it can, so the "start" event is at 0 s of the
	// recording; when the window cannot be read back yet, every frame of the warm-up tries again.
	if (!RecordDir.IsEmpty() && !Recorder.IsValid())
	{
		Recorder = MakeShared<FCSPlaytestRecorder>();
		RecordStartTries = 120;
		Recorder->Start(RecordDir);
	}
	Log(TEXT("start"), FString::Join(Scenarios, TEXT(",")), {});
	StartLogWatch();
	UE_LOG(LogCombatSimulator, Log, TEXT("UCSPlaytestRunner: playing %s (%d steps), log %s"), *FString::Join(Scenarios, TEXT(", ")), Steps.Num(), *LogPath);
}

void UCSPlaytestRunner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopLogWatch();
	StopRecording();
	AHUD::OnHUDPostRender.Remove(HudHandle);
	HudHandle.Reset();
	if (ReviewCamera)
	{
		ReviewCamera->Destroy();
		ReviewCamera = nullptr;
	}
	if (MotionBlurBefore.IsSet())
	{
		if (IConsoleVariable* MotionBlur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
		{
			MotionBlur->Set(MotionBlurBefore.GetValue(), ECVF_SetByCode);
		}
		MotionBlurBefore.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

FCSPlaytestContext UCSPlaytestRunner::MakeContext() const
{
	FCSPlaytestContext Context;
	Context.Runner = const_cast<UCSPlaytestRunner*>(this);
	Context.World = GetWorld();
	Context.Mode = Cast<ACSGameMode>(GetOwner());
	Context.Controller = Context.World ? Context.World->GetFirstPlayerController() : nullptr;
	return Context;
}

void UCSPlaytestRunner::Log(const FString& Event, const FString& Label, const TMap<FString, FString>& Data)
{
	const int32 Index = Event == TEXT("segment") || Event == TEXT("result") ? SegmentIndex : -1;
	const double RecordSeconds = Recorder.IsValid() && Recorder->IsRecording() ? Recorder->GetSeconds() : -1.0;
	const FString Line = MakeEventLine(Event, Index, Label, Data, FPlatformTime::Seconds() - StartRealSeconds, RecordSeconds);
	LogLines.Add(Line);
	if (!LogPath.IsEmpty())
	{
		FFileHelper::SaveStringToFile(Line + TEXT("\n"), *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
}

void UCSPlaytestRunner::StartStep(int32 Index)
{
	StepIndex = Index;
	StepSeconds = 0.f;
	Notes.Reset();
	FrameMs.Reset();
	GameMs.Reset();
	RenderMs.Reset();
	GpuMs.Reset();
	const FCSPlaytestStep& Step = Steps[Index];
	const FCSPlaytestContext Context = MakeContext();
	CameraMode = Step.Camera;
	bCameraPlaced = false;
	if (Context.Controller)
	{
		CameraSide = FRotationMatrix(FRotator(0.f, Context.Controller->GetControlRotation().Yaw, 0.f)).GetUnitAxis(EAxis::Y);
	}
	if (!Step.Label.IsEmpty())
	{
		++SegmentIndex;
		CurrentLabel = Step.Label;
		const TCHAR* Camera = Step.Camera == ECSReviewCamera::Side ? TEXT("side") : Step.Camera == ECSReviewCamera::Front ? TEXT("front")
			: Step.Camera == ECSReviewCamera::SideOfDummy ? TEXT("side of the dummy")
			: Step.Camera == ECSReviewCamera::Quarter ? TEXT("quarter") : TEXT("player");
		Log(TEXT("segment"), Step.Label, {{TEXT("camera"), Camera}});
		UE_LOG(LogCombatSimulator, Log, TEXT("UCSPlaytestRunner: %d %s"), SegmentIndex, *Step.Label);
	}
	if (!FMath::IsNearlyEqual(Step.TimeDilation, 1.f) && Context.World && Context.World->GetWorldSettings())
	{
		Context.World->GetWorldSettings()->SetTimeDilation(Step.TimeDilation);
	}
	if (Step.OnStart)
	{
		Step.OnStart(Context);
	}
}

void UCSPlaytestRunner::EndStep()
{
	const FCSPlaytestStep& Step = Steps[StepIndex];
	if (Step.OnEnd)
	{
		Step.OnEnd(MakeContext());
	}
	if (!FMath::IsNearlyEqual(Step.TimeDilation, 1.f))
	{
		const FCSPlaytestContext Context = MakeContext();
		if (Context.World && Context.World->GetWorldSettings())
		{
			Context.World->GetWorldSettings()->SetTimeDilation(1.f);
		}
	}
	if (!Step.Label.IsEmpty())
	{
		NoteFrameTimes();
		Log(TEXT("result"), Step.Label, Notes);
		TArray<FString> Parts;
		for (const TPair<FString, FString>& Pair : Notes)
		{
			Parts.Add(Pair.Key + TEXT(": ") + Pair.Value);
		}
		LastResult = Parts.IsEmpty() ? FString() : Step.Label + TEXT(" -> ") + FString::Join(Parts, TEXT(", "));
	}
	else if (!Notes.IsEmpty())
	{
		Log(TEXT("note"), FString(), Notes);
	}
}

void UCSPlaytestRunner::Finish()
{
	bRunning = false;
	StopLogWatch();
	Log(TEXT("end"), FString(), {});
	StopRecording();
	SetComponentTickEnabled(false);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC)
	{
		PC->SetViewTarget(PC->GetPawn());
	}
	if (bQuitWhenDone && World)
	{
		UE_LOG(LogCombatSimulator, Log, TEXT("UCSPlaytestRunner: done; quitting"));
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
	}
}

void UCSPlaytestRunner::StopRecording()
{
	if (!Recorder.IsValid())
	{
		return;
	}
	if (!Recorder->IsRecording())
	{
		Log(TEXT("recorded"), FString(), {{TEXT("frames"), TEXT("0")}, {TEXT("problem"), Recorder->GetProblem()}});
		Recorder.Reset();
		return;
	}
	Recorder->Stop();
	Log(TEXT("recorded"), FString(), {
		{TEXT("frames"), FString::Printf(TEXT("%lld"), Recorder->GetFramesWritten())},
		{TEXT("filled"), FString::Printf(TEXT("%lld"), Recorder->GetFramesFilled())},
		{TEXT("fps"), FString::Printf(TEXT("%.3f"), Recorder->GetFps())}});
	Recorder.Reset();
}

void UCSPlaytestRunner::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bRunning)
	{
		return;
	}
	// Every frame of the play-test, the warm-up and the pause screen included (the runner ticks while paused).
	if (Recorder.IsValid())
	{
		if (!Recorder->IsRecording() && RecordStartTries > 0)
		{
			--RecordStartTries;
			if (!Recorder->Start(RecordDir) && RecordStartTries == 0)
			{
				UE_LOG(LogCombatSimulator, Warning, TEXT("UCSPlaytestRunner: cannot record: %s"), *Recorder->GetProblem());
				Log(TEXT("note"), FString(), {{TEXT("recording failed"), Recorder->GetProblem()}});
			}
		}
		Recorder->Tick();
	}
	DrainLog();
	if (WarmupSeconds > 0.f)
	{
		WarmupSeconds -= DeltaTime;
		return;
	}
	if (StepIndex == INDEX_NONE)
	{
		StartStep(0);
	}
	else
	{
		// The frame just drawn belongs to the step under way (the first tick of a step has none of its own yet).
		SampleFrameTimes();
	}
	const FCSPlaytestStep* Step = &Steps[StepIndex];
	StepSeconds += DeltaTime;
	if (Step->OnTick)
	{
		Step->OnTick(MakeContext(), StepSeconds, DeltaTime);
	}
	UpdateCamera(DeltaTime);
	while (StepSeconds >= Step->Seconds)
	{
		EndStep();
		if (StepIndex + 1 >= Steps.Num())
		{
			Finish();
			return;
		}
		StartStep(StepIndex + 1);
		Step = &Steps[StepIndex];
		if (Step->Seconds > 0.f)
		{
			break;
		}
	}
}

void UCSPlaytestRunner::StartLogWatch()
{
	StopLogWatch();
	LogWatch = MakeShared<FCSPlaytestLogWatch>();
	GLog->AddOutputDevice(LogWatch.Get());
}

void UCSPlaytestRunner::StopLogWatch()
{
	if (!LogWatch.IsValid())
	{
		return;
	}
	GLog->RemoveOutputDevice(LogWatch.Get());
	DrainLog();
	LogWatch.Reset();
}

void UCSPlaytestRunner::DrainLog()
{
	if (!LogWatch.IsValid())
	{
		return;
	}
	for (const FCSPlaytestLogLine& Line : LogWatch->Drain())
	{
		Log(TEXT("log"), bRunning && StepIndex != INDEX_NONE ? CurrentLabel : FString(), {
			{TEXT("category"), Line.Category}, {TEXT("verbosity"), Line.Verbosity}, {TEXT("text"), Line.Text}});
	}
}

void UCSPlaytestRunner::SampleFrameTimes()
{
	if (!Steps.IsValidIndex(StepIndex) || Steps[StepIndex].Label.IsEmpty())
	{
		return;
	}
	const float Game = float(FPlatformTime::ToMilliseconds(GGameThreadTime));
	const float Render = float(FPlatformTime::ToMilliseconds(GRenderThreadTime));
	const float Gpu = float(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
	GameMs.Add(Game);
	RenderMs.Add(Render);
	GpuMs.Add(Gpu);
	FrameMs.Add(FMath::Max3(Game, Render, Gpu));
}

void UCSPlaytestRunner::NoteFrameTimes()
{
	if (FrameMs.IsEmpty())
	{
		return;
	}
	const FCSFrameTimeStats Frame = FCSFrameTimeStats::Of(FrameMs, HitchMs);
	Notes.Add(TEXT("time: frames"), FString::FromInt(Frame.Frames));
	Notes.Add(TEXT("time: frame avg ms"), FString::Printf(TEXT("%.1f"), Frame.Average));
	Notes.Add(TEXT("time: frame p95 ms"), FString::Printf(TEXT("%.1f"), Frame.P95));
	Notes.Add(TEXT("time: frame worst ms"), FString::Printf(TEXT("%.1f"), Frame.Worst));
	Notes.Add(TEXT("time: hitches"), FString::FromInt(Frame.Hitches));
	Notes.Add(TEXT("time: game p95 ms"), FString::Printf(TEXT("%.1f"), FCSFrameTimeStats::Of(GameMs, HitchMs).P95));
	Notes.Add(TEXT("time: render p95 ms"), FString::Printf(TEXT("%.1f"), FCSFrameTimeStats::Of(RenderMs, HitchMs).P95));
	Notes.Add(TEXT("time: gpu p95 ms"), FString::Printf(TEXT("%.1f"), FCSFrameTimeStats::Of(GpuMs, HitchMs).P95));
	Notes.Add(FString::Printf(TEXT("check: frame time p95 within %.1f ms"), FrameBudgetMs), Frame.P95 <= FrameBudgetMs ? TEXT("ok") : TEXT("FAILED"));
}

void UCSPlaytestRunner::UpdateCamera(float DeltaTime)
{
	const FCSPlaytestContext Context = MakeContext();
	APlayerController* PC = Context.Controller;
	ACSCharacter* Self = Context.Player();
	if (!PC || !Self)
	{
		return;
	}
	if (CameraMode == ECSReviewCamera::Player || !ReviewCamera)
	{
		if (PC->GetViewTarget() != Self)
		{
			PC->SetViewTarget(Self);
		}
		return;
	}
	// Frame the player and, when it is near, the dummy: the point between them, far enough back
	// to see both whole. The body's own position (the pelvis) is followed, so a ragdoll stays in view.
	FVector Focus = Self->GetMesh()->GetSocketLocation(TEXT("pelvis"));
	float Distance = 420.f;
	const ACSTargetDummy* FollowDummy = CameraMode == ECSReviewCamera::SideOfDummy ? Context.Dummy() : nullptr;
	if (FollowDummy)
	{
		Focus = FollowDummy->GetMesh()->GetSocketLocation(TEXT("pelvis"));
		Distance = 480.f;
	}
	else if (const ACSTargetDummy* Target = Context.Dummy())
	{
		const FVector Other = Target->GetMesh()->GetSocketLocation(TEXT("pelvis"));
		const float Apart = float(FVector::Dist2D(Other, Focus));
		if (Apart < 500.f)
		{
			Focus = (Focus + Other) * 0.5;
			Distance += Apart * 0.6f;
		}
	}
	Focus.Z += 10.f;
	FVector Wanted;
	if (CameraMode == ECSReviewCamera::Front)
	{
		const FVector Forward = FRotationMatrix(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f)).GetUnitAxis(EAxis::X);
		Wanted = Focus + Forward * Distance + FVector(0.f, 0.f, 35.f);
	}
	else if (CameraMode == ECSReviewCamera::Quarter)
	{
		// Closer, at chest height, ahead and to the left: the lead side, where the jab and the hooks show.
		const FVector Forward = FRotationMatrix(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f)).GetUnitAxis(EAxis::X);
		Focus.Z += 35.f;
		Wanted = Focus + (Forward * 0.4f - CameraSide * 0.92f).GetSafeNormal() * Distance * 0.65f + FVector(0.f, 0.f, 10.f);
	}
	else
	{
		Wanted = Focus + CameraSide * Distance + FVector(0.f, 0.f, 35.f);
	}
	const FVector Current = ReviewCamera->GetActorLocation();
	const float Alpha = bCameraPlaced ? 1.f - FMath::Exp(-DeltaTime / 0.15f) : 1.f;
	const FVector Location = FMath::Lerp(Current, Wanted, Alpha);
	ReviewCamera->SetActorLocationAndRotation(Location, (Focus - Location).Rotation());
	bCameraPlaced = true;
	if (PC->GetViewTarget() != ReviewCamera)
	{
		PC->SetViewTarget(ReviewCamera);
	}
}

void UCSPlaytestRunner::DrawLabel(AHUD* HUD, UCanvas* Canvas)
{
	if (!bRunning || !HUD || !Canvas || HUD->GetWorld() != GetWorld() || !GEngine || CurrentLabel.IsEmpty())
	{
		return;
	}
	const UFont* Large = GEngine->GetLargeFont();
	const UFont* Small = GEngine->GetSmallFont();
	const FString Title = FString::Printf(TEXT("PLAYTEST %d  %s"), SegmentIndex, *CurrentLabel);
	// Scaled with the screen, so it can be read in a contact sheet's small frames.
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 450.f);
	auto DrawScaled = [Canvas, Scale](const UFont* Font, const FString& Text, float X, float Y, const FColor& Colour)
	{
		Canvas->SetDrawColor(FColor::Black);
		Canvas->DrawText(Font, Text, X + 2.f, Y + 2.f, Scale, Scale);
		Canvas->SetDrawColor(Colour);
		Canvas->DrawText(Font, Text, X, Y, Scale, Scale);
	};
	DrawScaled(Large, Title, 24.f, Canvas->ClipY - 40.f * Scale - 30.f, FColor(255, 255, 255));
	if (!LastResult.IsEmpty())
	{
		DrawScaled(Small, LastResult, 24.f, Canvas->ClipY - 14.f * Scale - 16.f, FColor(200, 230, 255));
	}
}
