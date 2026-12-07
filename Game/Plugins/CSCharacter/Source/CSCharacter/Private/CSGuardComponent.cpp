#include "CSGuardComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "CSAnimInstance.h"
#include "CSCharacter.h"
#include "CSMovementTuning.h"
#include "CSPhysicsBodyComponent.h"
#include "CSStaminaComponent.h"
#include "CSStrikeComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/BodyInstance.h"

FCSDodged UCSGuardComponent::OnDodged;

UCSGuardComponent::UCSGuardComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the animation pose is set: the fists are steered against it, as the punch's are.
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

ACSCharacter* UCSGuardComponent::GetCharacter() const
{
	return Cast<ACSCharacter>(GetOwner());
}

const UCSMovementTuning& UCSGuardComponent::GetTuning() const
{
	const ACSCharacter* Character = GetCharacter();
	return Character ? Character->GetActiveTuning() : *GetDefault<UCSMovementTuning>();
}

bool UCSGuardComponent::IsStanding() const
{
	const ACSCharacter* Character = GetCharacter();
	const UCSPhysicsBodyComponent* Physics = Character ? Character->GetPhysicsBody() : nullptr;
	if (!Character || Character->IsRagdolled())
	{
		return false;
	}
	if (!Physics)
	{
		return true;
	}
	const ECSBodyState State = Physics->GetState();
	return State == ECSBodyState::Normal || State == ECSBodyState::Hit;
}

void UCSGuardComponent::SetBlockHeld(bool bHeld)
{
	bBlockHeld = bHeld;
}

bool UCSGuardComponent::IsGuardUp() const
{
	if (!bBlockHeld || IsDodging() || !IsStanding())
	{
		return false;
	}
	const ACSCharacter* Character = GetCharacter();
	// Out of stamina: the arms will not hold the guard until some has come back.
	if (const UCSStaminaComponent* Stamina = Character ? Character->GetStamina() : nullptr; Stamina && Stamina->IsExhausted())
	{
		return false;
	}
	const UCSStrikeComponent* Strike = Character ? Character->GetStrike() : nullptr;
	// A punch out opens the guard until the arm is on its way back.
	return !Strike || Strike->GetPhase() == ECSStrikePhase::None || Strike->GetPhase() == ECSStrikePhase::Recover;
}

bool UCSGuardComponent::IsInFront(const FVector& Facing, const FVector& ToFrom, float AngleDegrees)
{
	const FVector Flat = ToFrom.GetSafeNormal2D();
	const FVector Ahead = Facing.GetSafeNormal2D();
	if (Flat.IsNearlyZero() || Ahead.IsNearlyZero())
	{
		// Right on top of the character: nothing to tell; the guard takes it.
		return true;
	}
	return FVector::DotProduct(Flat, Ahead) >= FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(AngleDegrees, 0.f, 180.f)));
}

ECSGuardHeight UCSGuardComponent::GetGuardHeight() const
{
	if (!IsGuardUp())
	{
		return ECSGuardHeight::None;
	}
	const ACSCharacter* Character = GetCharacter();
	return Character && Character->bIsCrouched ? ECSGuardHeight::Body : ECSGuardHeight::High;
}

float UCSGuardComponent::GetSplitHeight() const
{
	const ACSCharacter* Character = GetCharacter();
	if (!Character)
	{
		return 0.f;
	}
	const USkeletalMeshComponent* Body = Character->GetMesh();
	if (Body && Body->GetBoneIndex(GuardSplitBone) != INDEX_NONE)
	{
		return float(Body->GetSocketLocation(GuardSplitBone).Z);
	}
	return float(Character->GetActorLocation().Z);
}

float UCSGuardComponent::OffHeightShare(float Distance, float Near, float Far, float Falloff)
{
	const float Alpha = Falloff > 0.f ? FMath::Clamp(FMath::Abs(Distance) / Falloff, 0.f, 1.f) : 1.f;
	return FMath::Clamp(FMath::Lerp(Near, Far, Alpha), 0.f, 1.f);
}

float UCSGuardComponent::Absorbs(const FVector& From, const FVector& HitPoint, bool& bOutBlocked) const
{
	bOutBlocked = false;
	const ACSCharacter* Character = GetCharacter();
	const ECSGuardHeight Height = GetGuardHeight();
	if (!Character || Height == ECSGuardHeight::None)
	{
		return 0.f;
	}
	const UCSMovementTuning& T = GetTuning();
	if (!IsInFront(Character->GetActorForwardVector(), From - Character->GetActorLocation(), T.BlockAngle))
	{
		return 0.f;
	}
	const float Absorb = FMath::Clamp(T.BlockAbsorb, 0.f, 1.f);
	// Above the split for the high guard, below it for the body guard: positive means past the
	// split on the side the guard does not cover.
	const float Above = float(HitPoint.Z) - GetSplitHeight();
	const float Past = Height == ECSGuardHeight::High ? -Above : Above;
	if (Past <= 0.f)
	{
		bOutBlocked = true;
		return Absorb;
	}
	return Absorb * OffHeightShare(Past, T.BlockOffHeightAbsorb, T.BlockOffHeightAbsorbFar, T.BlockOffHeightFalloff);
}

bool UCSGuardComponent::Covers(const FVector& From, const FVector& HitPoint) const
{
	bool bBlocked = false;
	Absorbs(From, HitPoint, bBlocked);
	return bBlocked;
}

bool UCSGuardComponent::IsDodging() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < DodgeEnd;
}

bool UCSGuardComponent::Dodge(const FVector& Direction)
{
	ACSCharacter* Character = GetCharacter();
	const UWorld* World = GetWorld();
	const UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Character || !World || !Move || !Move->IsMovingOnGround() || !IsStanding())
	{
		return false;
	}
	const UCSMovementTuning& T = GetTuning();
	const double Now = World->GetTimeSeconds();
	if (T.DodgeSpeed <= 0.f || T.DodgeSeconds <= 0.f || Now < DodgeEnd + T.DodgeCooldownSeconds)
	{
		return false;
	}
	const UCSStrikeComponent* Strike = Character->GetStrike();
	if (Strike && (Strike->GetPhase() == ECSStrikePhase::Windup || Strike->GetPhase() == ECSStrikePhase::Strike))
	{
		return false;
	}
	UCSStaminaComponent* Stamina = Character->GetStamina();
	if (Stamina && !Stamina->CanAfford(T.DodgeStaminaCost))
	{
		return false;
	}
	if (Stamina)
	{
		Stamina->Spend(T.DodgeStaminaCost);
	}
	const FVector Flat = Direction.GetSafeNormal2D();
	DodgeDirection = Flat.IsNearlyZero() ? -Character->GetActorForwardVector().GetSafeNormal2D() : Flat;
	DodgeStart = Now;
	DodgeEnd = Now + T.DodgeSeconds;
	++DodgeCount;
	OnDodged.Broadcast(Character);
	return true;
}

bool UCSGuardComponent::HasFloorAhead(const UCharacterMovementComponent& Move) const
{
	// As the punch's step in: walkable floor a stride ahead along the dodge, within a step down.
	const ACSCharacter* Character = GetCharacter();
	const UWorld* World = GetWorld();
	if (!Character || !World)
	{
		return false;
	}
	const FVector Ahead = Character->GetActorLocation() + DodgeDirection * (Character->GetSimpleCollisionRadius() + 30.f);
	const float Below = Character->GetSimpleCollisionHalfHeight() + Move.MaxStepHeight + 10.f;
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CSGuardDodge), false, Character);
	return World->LineTraceSingleByChannel(Floor, Ahead, Ahead - FVector(0.f, 0.f, Below), ECC_Visibility, Params) && Move.IsWalkable(Floor);
}

float UCSGuardComponent::ApplyToMovement(UCharacterMovementComponent& Move, float Cap, float JogSpeed)
{
	const UCSMovementTuning& T = GetTuning();
	if (IsDodging())
	{
		if (!Move.IsMovingOnGround() || !IsStanding() || !HasFloorAhead(Move))
		{
			// Off the ground, down, or at an edge: the dodge ends here rather than carry on as a launch.
			DodgeEnd = FMath::Min(DodgeEnd, GetWorld()->GetTimeSeconds());
			return Cap;
		}
		// Set every frame: a single push would be braked away by ground friction within a step.
		Move.Velocity = DodgeDirection * T.DodgeSpeed + FVector(0.f, 0.f, Move.Velocity.Z);
		return FMath::Max(Cap, T.DodgeSpeed);
	}
	if (IsGuardUp())
	{
		return FMath::Min(Cap, JogSpeed) * T.BlockSpeedScale;
	}
	return Cap;
}

float UCSGuardComponent::GetAnimationOverrideShare() const
{
	const ACSCharacter* Character = GetCharacter();
	const USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
	const UCSAnimInstance* Anim = Body ? Cast<UCSAnimInstance>(Body->GetAnimInstance()) : nullptr;
	return IsGuardUp() && BlockClipWeight > 0.f && Anim && Anim->IsBlockShown() ? BlockClipWeight : 0.f;
}

void UCSGuardComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ACSCharacter* Character = GetCharacter();
	UCSPhysicsBodyComponent* Physics = Character ? Character->GetPhysicsBody() : nullptr;
	const UCSStrikeComponent* Strike = Character ? Character->GetStrike() : nullptr;
	const bool bUp = IsGuardUp();
	const float Share = GetAnimationOverrideShare();
	const bool bClip = Share > 0.f;
	if (Strike && Strike->IsPlayingClip())
	{
		// The strike owns the override while its clip plays, and hands it back at this share.
		bShowingClip = bClip;
	}
	else if (bClip && Physics)
	{
		Physics->SetAnimationOverride(Share);
		bShowingClip = true;
	}
	else if (bShowingClip)
	{
		if (Physics)
		{
			Physics->SetAnimationOverride(0.f);
		}
		bShowingClip = false;
	}
	if (bUp && !bClip)
	{
		DriveFists(DeltaTime);
	}
}

void UCSGuardComponent::DriveFists(float DeltaTime)
{
	const ACSCharacter* Character = GetCharacter();
	USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
	const UCSStrikeComponent* Strike = Character ? Character->GetStrike() : nullptr;
	if (!Body || !Strike || Body->GetBoneIndex(HeadBone) == INDEX_NONE)
	{
		return;
	}
	// The facing (the aim in a combat stance): the guard is in front of the face (or the ribs, for the
	// body guard), whichever way the legs go.
	const FVector Ahead = Character->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Ahead);
	const bool bBodyGuard = GetGuardHeight() == ECSGuardHeight::Body && Body->GetBoneIndex(GuardSplitBone) != INDEX_NONE;
	const FVector Centre = bBodyGuard
		? Body->GetSocketLocation(GuardSplitBone) + Ahead * BodyGuardForward - FVector(0.f, 0.f, BodyGuardDrop)
		: Body->GetSocketLocation(HeadBone) + Ahead * GuardForward - FVector(0.f, 0.f, GuardDrop);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		// Index 0 is the right hand (the strike component's order).
		FBodyInstance* Fist = Body->GetBodyInstance(Strike->HandBones[Index]);
		if (!Fist || !Fist->IsValidBodyInstance() || !Fist->IsInstanceSimulatingPhysics())
		{
			Fist = Body->GetBodyInstance(Strike->ForearmBones[Index]);
		}
		if (!Fist || !Fist->IsValidBodyInstance() || !Fist->IsInstanceSimulatingPhysics())
		{
			continue;
		}
		const float Side = Index == 0 ? GuardSide : -GuardSide;
		const FVector Goal = Centre + Right * Side;
		const FVector Hand = Body->GetSocketLocation(Strike->HandBones[Index]);
		Fist->SetLinearVelocity(UCSStrikeComponent::ComputeDriveVelocity(Hand, Goal, DeltaTime, GuardSpeed, Character->GetVelocity()), false);
	}
}
