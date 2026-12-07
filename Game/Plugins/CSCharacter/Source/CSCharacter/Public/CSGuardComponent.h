#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CSGuardComponent.generated.h"

class ACSCharacter;
class UCharacterMovementComponent;
class UCSMovementTuning;
class USkeletalMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FCSDodged, ACSCharacter* /* Who */);

/** Which guard is up (decision 0026): none, the high guard, or the body guard (block held while crouched). */
UENUM(BlueprintType)
enum class ECSGuardHeight : uint8
{
	None,
	High,
	Body,
};

/**
 * The defence of a CS character: a block that is held and a dodge that is pressed.
 *
 * Block. While the block is held the guard is up (IsGuardUp), unless the character is down or
 * getting up, is dodging, is out of stamina (UCSStaminaComponent::IsExhausted; a blocked hit costs
 * stamina, so a guard held under a beating gives way), or has a punch out: a punch thrown from the guard opens it until the arm
 * is back (strike phase None or Recover). With the guard up both fists are steered every frame to
 * points in front of the head, through the physics body as the punch steers one (no clip), and
 * movement is held to BlockSpeedScale of at most a jog.
 *
 * Two guards (decision 0026). The block held standing is the high guard (fists at the chin); held
 * while crouched it is the body guard (fists and elbows in front of the ribs). The heights are split
 * at GuardSplitBone. A hit from in front (within BlockAngle of the facing) at the guard's own height
 * keeps only 1 - BlockAbsorb of its force and counts as Blocked, not landed. A hit from in front at
 * the other height lands, but the guard takes a share of BlockAbsorb that falls from
 * BlockOffHeightAbsorb at the split to BlockOffHeightAbsorbFar at BlockOffHeightFalloff from it
 * (UCSPhysicsBodyComponent::ReceiveContact asks Absorbs). A blocked hit that is still past the
 * knockdown threshold knocks the character down anyway: a big enough hit breaks a guard.
 *
 * Dodge. A press starts a quick step: for DodgeSeconds the character moves at DodgeSpeed along the
 * way it was moving, or straight back when it was not, then DodgeCooldownSeconds must pass before
 * the next. It costs DodgeStaminaCost and does not start without it. Only on the ground, standing
 * (body Normal or Hit), and not during a punch; no punch
 * starts during it. It ends early at an edge (no walkable floor ahead), so it never launches the
 * character off a ledge. It is a real
 * step with no immunity: a punch misses because the body is no longer where it was going.
 *
 * Tuning (UCSMovementTuning, group Defence): BlockAbsorb, BlockAngle, BlockOffHeightAbsorb,
 * BlockOffHeightAbsorbFar, BlockOffHeightFalloff, BlockSpeedScale, DodgeSpeed, DodgeSeconds,
 * DodgeCooldownSeconds.
 */
UCLASS(ClassGroup = CS, meta = (BlueprintSpawnableComponent))
class CSCHARACTER_API UCSGuardComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCSGuardComponent();

	/** The block key: held is true, let go is false. */
	UFUNCTION(BlueprintCallable, Category = "CS|Guard")
	void SetBlockHeld(bool bHeld);

	UFUNCTION(BlueprintPure, Category = "CS|Guard")
	bool IsBlockHeld() const { return bBlockHeld; }

	/** The block is held and nothing keeps the guard down (see the class comment). */
	UFUNCTION(BlueprintPure, Category = "CS|Guard")
	bool IsGuardUp() const;

	/** Which guard is up: None while the guard is down, Body while crouched, High otherwise. */
	UFUNCTION(BlueprintPure, Category = "CS|Guard")
	ECSGuardHeight GetGuardHeight() const;

	/**
	 * The share of a hit at HitPoint, struck from From, that the guard takes (0: none). bOutBlocked
	 * is true when the guard fully covers it: up, From in front, HitPoint at the guard's height.
	 */
	float Absorbs(const FVector& From, const FVector& HitPoint, bool& bOutBlocked) const;

	/** The guard is up and fully covers a hit at HitPoint from From (see Absorbs). */
	bool Covers(const FVector& From, const FVector& HitPoint) const;

	/** World height of the split between the high and the body guard (GuardSplitBone, or the actor's middle). */
	float GetSplitHeight() const;

	/**
	 * Off-height share of BlockAbsorb for a hit Distance cm from the split: Near at the split,
	 * falling linearly to Far at Falloff and beyond.
	 */
	static float OffHeightShare(float Distance, float Near, float Far, float Falloff);

	/** From (relative to the character, seen from above) is within AngleDegrees of Facing. */
	static bool IsInFront(const FVector& Facing, const FVector& ToFrom, float AngleDegrees);

	/** Starts a dodge along Direction (flattened; zero: straight back). False when one cannot start now. */
	UFUNCTION(BlueprintCallable, Category = "CS|Guard")
	bool Dodge(const FVector& Direction);

	UFUNCTION(BlueprintPure, Category = "CS|Guard")
	bool IsDodging() const;

	/** The way the dodge under way, or the last one, went (flat, unit). */
	const FVector& GetDodgeDirection() const { return DodgeDirection; }

	/** Dodges since play began. */
	int32 GetDodgeCount() const { return DodgeCount; }

	/** Hits taken on the guard since play began (counted by the physics body). */
	int32 GetBlockedCount() const { return BlockedCount; }
	void NoteBlocked() { ++BlockedCount; }

	/** Hits from in front at the height the guard does not cover, which it took a share of but did not block. */
	int32 GetUnderGuardCount() const { return UnderGuardCount; }
	void NoteUnderGuard() { ++UnderGuardCount; }

	/**
	 * Called by the character every tick, before its movement runs: during a dodge sets the
	 * movement velocity to the dodge, and returns the speed cap the movement should use from Cap
	 * (the dodge speed while dodging, Cap held down while the guard is up, Cap otherwise).
	 */
	float ApplyToMovement(UCharacterMovementComponent& Move, float Cap, float JogSpeed);

	/** Every dodge started, by anyone. */
	static FCSDodged OnDodged;

	/** How far in front of the head the fists are held, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard", meta = (Units = "cm"))
	float GuardForward = 24.f;

	/** How far each fist is from the middle, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard", meta = (Units = "cm"))
	float GuardSide = 11.f;

	/** How far below the head bone the fists are held, cm (about chin height). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard", meta = (Units = "cm"))
	float GuardDrop = 8.f;

	/** The fastest a fist is moved to its guard point, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard", meta = (Units = "cm/s"))
	float GuardSpeed = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard")
	FName HeadBone = TEXT("head");

	/** Hits at or above this bone are high, below it body (decision 0026): about the upper chest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard")
	FName GuardSplitBone = TEXT("spine_05");

	/** The body guard: how far below GuardSplitBone the fists are held, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard", meta = (Units = "cm"))
	float BodyGuardDrop = 10.f;

	/** The body guard: how far in front of the body the fists are held, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard", meta = (Units = "cm"))
	float BodyGuardForward = 20.f;

	/**
	 * While the high guard clip shows (UCSAnimInstance::IsBlockShown), the upper body shows it by
	 * this much over the simulation (decision 0025), and the fists are not steered. 0: steered.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Guard", meta = (ClampMin = "0", ClampMax = "1"))
	float BlockClipWeight = 0.8f;

	/**
	 * The animation override the guard asks for: BlockClipWeight while the guard is up and the block
	 * clip shows, else 0. While a strike clip plays the strike owns the override and writes the
	 * larger of its own weight and this, so the two never write it in the same frame (issue #136).
	 */
	float GetAnimationOverrideShare() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	ACSCharacter* GetCharacter() const;
	const UCSMovementTuning& GetTuning() const;
	/** Standing on its own feet: physics body Normal or Hit, not ragdolled. */
	bool IsStanding() const;
	void DriveFists(float DeltaTime);
	/** The block clip's weight is applied (so it is taken off once when the block ends). */
	bool bShowingClip = false;
	/** Walkable floor a stride ahead along the dodge. */
	bool HasFloorAhead(const UCharacterMovementComponent& Move) const;

	bool bBlockHeld = false;
	double DodgeStart = -1000.0;
	double DodgeEnd = -1000.0;
	FVector DodgeDirection = FVector::BackwardVector;
	int32 DodgeCount = 0;
	int32 BlockedCount = 0;
	int32 UnderGuardCount = 0;
};
