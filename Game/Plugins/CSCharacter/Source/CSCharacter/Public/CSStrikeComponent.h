#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CSPhysicsBodyComponent.h"
#include "CSStrikeMove.h"
#include "CSStrikeComponent.generated.h"

class ACSCharacter;
class UCSMovementTuning;
class USkeletalMeshComponent;
class UAnimMontage;
class UAnimSequenceBase;
class ACSWeapon;

/** Where a strike is. */
UENUM(BlueprintType)
enum class ECSStrikePhase : uint8
{
	/** No strike: the arms follow the animation. */
	None,
	/** The fist is drawn back to the shoulder. */
	Windup,
	/** The fist is driven out along the aim; this is when it can hit. */
	Strike,
	/** The fist is let go and the arm returns to the animation; a new strike cannot start yet. */
	Recover,
};

DECLARE_MULTICAST_DELEGATE_OneParam(FCSStrikeStarted, ACSCharacter* /* Attacker */);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FCSStrikeLanded, ACSCharacter* /* Attacker */, AActor* /* Victim */, ECSContactResult /* None for a prop */);

/**
 * The first melee attack of a CS character: a straight punch, thrown with alternating hands.
 *
 * There is no punch animation. The arms are simulated bodies that physical animation pulls toward
 * the animated pose (UCSPhysicsBodyComponent, Normal state); a punch takes one hand away from that
 * for a moment and steers it: back to the shoulder (Windup), then out to a point PunchReach along
 * the aim from the middle of the chest at up to PunchSpeed (Strike), then lets it go (Recover) and
 * the arm swings back to the animation by itself. The fist is steered by setting its body's velocity
 * toward a target every frame, so the rest of the arm follows through its joints and whatever the
 * fist runs into stops it. The target is on the centre line, not straight out from the shoulder: both
 * hands strike what the character faces. During Strike the chest is also pushed along the aim at
 * PunchLean, so the upper body goes into the punch: two characters cannot stand closer than their
 * capsules, and an arm alone barely reaches across that gap.
 *
 * The hit: during Strike the path of the fist is swept each frame. The first body of another
 * character it meets takes a contact hit through UCSPhysicsBodyComponent::ReceiveContact, the same
 * entry a thrown ball uses, as if something of PunchMass had arrived at the fist's top speed along
 * the aim. PunchMass is the part of the attacker's weight that is behind the fist, not the weight of
 * the hand. So a punch staggers or knocks down by the rules of every other hit, lands on the body
 * part it touched, and is seen by anything that listens for hits. A simulated prop in the way gets
 * the velocity change that momentum would give it, at most ContactImpulseMax. One strike hits one
 * character and each prop once. A character that is already down is passed over: the punch has not
 * landed on it and can still land on someone behind it. A punch taken on a guard (result Blocked)
 * ends there for that character: it is contact, not a landed hit (WasBlocked).
 *
 * Target: a punch goes for the nearest standing character in front of the aim (within
 * PunchAssistRange and PunchAssistAngle, the angle opening to 90 degrees within arm's length;
 * FindTarget). The aim is turned toward the point of its
 * body the player looks at (GetAimPointOn) when the punch starts and again when the strike starts, and while it is out of the arm's reach the
 * character steps in toward it at PunchLungeSpeed, from the start of the punch, to where it stood
 * when the punch started (a target that steps away is not chased). With no target the punch goes straight along the aim.
 *
 * A strike cannot start while one is under way, while the character is ragdolled or getting up,
 * or without a physics body. Going down ends a strike at once.
 *
 * Moves (decision 0020): every strike is one of Moves (a jab, a straight, a hook from either side,
 * a kick), which scales the punch tuning: its times, reach, speed and weight. A hook's fist comes
 * around from the side; a kick simulates the rear leg for its length
 * (UCSPhysicsBodyComponent::SetLimbSimulated) and steers the foot as a punch steers the fist. Each
 * costs stamina (UCSStaminaComponent); one thrown without enough is tired: its speed and weight are
 * times TiredStrikeScale and its wind-up divided by it.
 *
 * Tuning (UCSMovementTuning, group Punch): PunchWindupSeconds, PunchStrikeSeconds,
 * PunchRecoverSeconds, PunchReach, PunchSpeed, PunchLean, PunchMass.
 */
UCLASS(ClassGroup = CS, meta = (BlueprintSpawnableComponent))
class CSCHARACTER_API UCSStrikeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCSStrikeComponent();

	/**
	 * The attack key's punch: a jab, or a straight right after a jab (in the jab's recovery, or
	 * within ComboSeconds of its end), so pressing again throws a one-two. False when a strike
	 * cannot start.
	 */
	UFUNCTION(BlueprintCallable, Category = "CS|Strike")
	bool StartPunch();

	/**
	 * Throws Move. False when a strike cannot start (see the class comment). A strike in its
	 * recovery for at least RecoverCancelSeconds is cut short for the new one (a combination).
	 */
	UFUNCTION(BlueprintCallable, Category = "CS|Strike")
	bool StartMove(ECSStrikeMove Move);

	/**
	 * The player's presses (Issue #91): StartPunch, or StartMove when bPunch is false. A press refused
	 * only because a strike is under way is remembered for StrikeBufferSeconds and thrown as soon as
	 * the strike under way can be cut short (RecoverCancelSeconds into its recovery) or ends; a
	 * buffered punch after a jab is the straight. Only the last press is kept. True when the strike
	 * started now. The opponent calls StartMove directly and is not buffered.
	 */
	bool RequestStrike(bool bPunch, ECSStrikeMove Move = ECSStrikeMove::Jab);

	/** A press is waiting for the strike under way. */
	bool HasBufferedStrike() const { return bHasBuffered; }

	/** Forgets a waiting press (a dodge, a block press, a hit taken, a knockdown). */
	void ClearBufferedStrike() { bHasBuffered = false; }

	/**
	 * How long a press made during a strike is kept for the next one, seconds (0: not kept). Counted
	 * from the press: every punch can be cut short about 0.35 s after it starts (its clip's wind-up
	 * and strike, then RecoverCancelSeconds), so 0.4 keeps a press made anywhere in a punch's wind-up
	 * or strike, while a press early in the much slower kick is dropped.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "0", Units = "s"))
	float StrikeBufferSeconds = 0.4f;

	/** The move under way, or the last one. */
	ECSStrikeMove GetMove() const { return MoveRow.Move; }

	/** The row a move uses. */
	const FCSStrikeMoveData& GetMoveData(ECSStrikeMove Move) const;

	/** The weight a hit of the strike under way (or the last one) lands with: PunchMass times the move's and the weapon's scales, less tired. */
	float GetStrikeMass() const { return MoveMass(); }

	/** The speed a hit of the strike under way (or the last one) lands at, cm/s. */
	float GetStrikeSpeed() const { return MoveSpeed(); }

	/** The weapon the swing under way (or the last one) was thrown with; null for a bare-handed strike. */
	ACSWeapon* GetSwingWeapon() const { return SwingWeapon.Get(); }

	/** The strike under way, or the last one, was thrown without enough stamina. */
	bool WasTired() const { return bTired; }

	/** One row per move, in ECSStrikeMove order (FCSStrikeMoveData::Defaults). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike")
	TArray<FCSStrikeMoveData> Moves;

	/** A punch within this long of a jab's end is the straight that follows it, seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "0", Units = "s"))
	float ComboSeconds = 1.2f;

	/** How far into a strike's recovery a new strike may cut it short, seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "0", Units = "s"))
	float RecoverCancelSeconds = 0.08f;

	/** The bones of the kicking (right) leg: foot, calf, thigh (the simulated chain's root). */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	FName KickBones[3] = {TEXT("foot_r"), TEXT("calf_r"), TEXT("thigh_r")};

	/** Radius of the swept foot, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "1", Units = "cm"))
	float FootRadius = 15.f;

	/** Ends the strike under way without a recovery. */
	void Cancel();

	UFUNCTION(BlueprintPure, Category = "CS|Strike")
	ECSStrikePhase GetPhase() const { return Phase; }

	/** Seconds in the current phase. */
	float GetPhaseSeconds() const { return PhaseSeconds; }

	/** The strike under way, or the last one, is with the right hand (or leg). */
	bool IsRightHand() const { return bRightHand; }

	/** Strikes started since play began. */
	int32 GetStrikeCount() const { return StrikeCount; }

	/** The strike under way, or the last one, hit a character. */
	bool HasLanded() const { return bLanded; }

	/** The strike under way, or the last one, was taken on a character's guard (UCSGuardComponent). */
	bool WasBlocked() const { return bBlocked; }

	/**
	 * When zero or more: the wind-up lasts this long, seconds, instead of PunchWindupSeconds. An
	 * opponent's slow wind-up is its tell (ACSOpponentController); the player's punch keeps the tuning.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CS|Strike")
	float WindupSecondsOverride = -1.f;

	/** The wind-up length in use: WindupSecondsOverride when set, else PunchWindupSeconds; times the move's scale, longer when tired. */
	float GetWindupSeconds() const;

	/** Other can be this character's target: anyone for a player, only a player for a character the game drives. */
	bool IsFoe(const ACSCharacter& Other) const;

	/** The farthest the fist got from the middle of the chest along the aim in the strike under way or the last one, cm. */
	float GetPeakReach() const { return PeakReach; }

	/** The fastest the fist moved in the strike under way or the last one, cm/s; for a clip strike, the speed it hits at. */
	float GetPeakSpeed() const { return PeakSpeed; }

	/** The character the strike under way, or the last one, went for; null when it went straight. */
	ACSCharacter* GetTarget() const { return Target.Get(); }

	/** The character a punch started now would go for (see the class comment); null when none qualifies. */
	ACSCharacter* FindTarget() const;

	/**
	 * Where on Victim a strike goes: the point of its body nearest the player's line of sight, held
	 * between just above its pelvis and its upper chest (AimTopBone). Looking level or up goes for
	 * the upper chest, high enough that in first person the fist comes into view; looking down goes
	 * lower. The head and neck are left out: they are narrow, and a punch aimed there misses.
	 */
	FVector GetAimPointOn(const ACSCharacter& Victim) const;

	/**
	 * A character whose feet (the bottom of its capsule) are higher or lower than this, cm, is on
	 * another floor and not a target. The feet, not the chest: a crouched target is on the same floor
	 * (issue #88).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "0", Units = "cm"))
	float MaxTargetHeightDifference = 60.f;

	/**
	 * The highest bone an aim point may reach: the upper chest. On the realistic body (decision 0022)
	 * spine_05 sits at the shoulder line where the neck starts, so a level punch went for the neck.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike")
	FName AimTopBone = TEXT("spine_04");

	/** The aim of the strike under way (fixed at its start, turned toward the target). */
	FVector GetStrikeAim() const { return StrikeAim; }

	/** Where a strike goes: the control rotation, its pitch held within MaxAimPitch; the actor's facing without a controller. */
	FVector GetAimDirection() const;

	/** World location of the striking hand (the right one before any strike). */
	FVector GetHandLocation() const;

	/** World location of the middle of the striking fist: FistOffset past the hand bone, along the forearm. */
	FVector GetFistLocation() const;

	/**
	 * Where the fist is steered in a phase: at its own shoulder (a little along the aim) in Windup,
	 * Reach along the aim from Chest (the point between the shoulders) in Strike. The shoulder itself
	 * in any other phase.
	 */
	static FVector ComputeHandTarget(ECSStrikePhase InPhase, const FVector& Shoulder, const FVector& Chest, const FVector& Aim, float Reach);

	/**
	 * Where a hook's fist is steered: out to its side (Outward) of the shoulder in Windup; in Strike,
	 * Reach along the aim from Chest and swept across from 40 cm outward to 10 cm inward over the
	 * strike (Progress 0 to 1), so it arrives from the side.
	 */
	static FVector ComputeHookTarget(ECSStrikePhase InPhase, const FVector& Shoulder, const FVector& Chest, const FVector& Aim,
		const FVector& Outward, float Reach, float Progress);

	/**
	 * Where a kick's foot is steered, from the hip (the thigh bone): chambered, knee up, in Windup;
	 * Reach out along the level aim at about hip height in Strike; under the hip otherwise.
	 */
	static FVector ComputeKickTarget(ECSStrikePhase InPhase, const FVector& Hip, const FVector& Aim, float Reach);

	/**
	 * The velocity that takes the fist from Hand to Target in one frame of DeltaTime, at most
	 * MaxSpeed, on top of BaseVelocity (the character's own motion). BaseVelocity alone when the
	 * frame has no length.
	 */
	static FVector ComputeDriveVelocity(const FVector& Hand, const FVector& Target, float DeltaTime, float MaxSpeed, const FVector& BaseVelocity);

	/** Every strike started, in any world; listeners check the attacker's world. */
	static FCSStrikeStarted OnStrikeStarted;

	/** Every strike that reached a character (with what the hit did) or a prop (None), in any world. */
	static FCSStrikeLanded OnStrikeLanded;

	/** The bones of the right and the left fist. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	FName HandBones[2] = {TEXT("hand_r"), TEXT("hand_l")};

	/** The bones of the right and the left forearm: steered when the hand has no body of its own. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	FName ForearmBones[2] = {TEXT("lowerarm_r"), TEXT("lowerarm_l")};

	/** The bones of the right and the left shoulder: where a punch starts from. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	FName ShoulderBones[2] = {TEXT("upperarm_r"), TEXT("upperarm_l")};

	/** The chest body that leans into a punch. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike")
	FName ChestBone = TEXT("spine_03");

	/** The aim's pitch is held within this, degrees, so a punch cannot go straight up or into the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "0", ClampMax = "89", Units = "deg"))
	float MaxAimPitch = 40.f;

	/**
	 * How far past the hand bone (the wrist) the middle of the fist is, cm, along the forearm. The
	 * sweep is centred there: centred on the wrist it ends short of what the knuckles touch.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "0", Units = "cm"))
	float FistOffset = 8.f;

	/** Radius of the swept fist, cm: a little more than the hand's body, which is stopped at the surface it hits. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Strike", meta = (ClampMin = "1", Units = "cm"))
	float FistRadius = 12.f;

	/**
	 * Strikes play their authored clips (decision 0025) when found: the clip is the motion, the
	 * upper body shows it as authored (UCSPhysicsBodyComponent::SetAnimationOverride), and the fist
	 * is swept along it. Off, or without the clip, the fist is steered through the physics body.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CS|Strike")
	bool bUseClips = true;

	/** The animation slot strike clips play in: the full-body slot of the character's AnimGraph. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	FName ClipSlot = TEXT("DefaultSlot");

	/**
	 * The slot a punch plays in when thrown walking: the upper body only, so the legs go on walking
	 * under it instead of sliding in the punch's planted stance. Kicks and step-ins stay full-body.
	 */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	FName MovingClipSlot = TEXT("UpperBody");

	/** The step in stops when the two capsules are this close (cm) or closer: the bodies have met. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike", meta = (ClampMin = "0", Units = "cm"))
	float StepInContactMargin = 6.f;

	/** Moving faster than this (cm/s) when a strike starts throws it on the move. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike", meta = (ClampMin = "0", Units = "cm/s"))
	float MovingStrikeSpeed = 60.f;

	/** Seconds a strike clip blends in from the stance, and out back to it. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike", meta = (ClampMin = "0", Units = "s"))
	float ClipBlendInSeconds = 0.06f;
	UPROPERTY(EditAnywhere, Category = "CS|Strike", meta = (ClampMin = "0", Units = "s"))
	float ClipBlendOutSeconds = 0.12f;

	/**
	 * A strike that lands on the head or neck snaps it back: the struck body is given this share of
	 * the strike's speed on top of the hit, so a clean shot is seen (decision 0025). 0: none.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CS|Strike", meta = (ClampMin = "0"))
	float HeadSnapScale = 0.8f;

	/**
	 * A punch that lands also rocks the struck body's whole upper body back by this share of the
	 * punch's speed (times the square root of its mass scale, so a hook rocks more than a jab): the
	 * hit chain alone (the head) springs straight back on the neck, which reads as no reaction. 0: none.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CS|Strike", meta = (ClampMin = "0"))
	float BodyRockShare = 0.1f;

	/** The bone the rock is given at: the middle of the chest, so the whole upper body takes it. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	FName BodyRockBone = TEXT("spine_03");

	/** The bones a head snap goes to. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike")
	TArray<FName> HeadBones = {TEXT("head"), TEXT("neck_02"), TEXT("neck_01")};

	/** The strike under way plays its authored clip. */
	bool IsPlayingClip() const { return Phase != ECSStrikePhase::None && Clip != nullptr; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	ACSCharacter* GetCharacter() const;
	USkeletalMeshComponent* GetBody() const;
	const UCSMovementTuning& GetTuning() const;
	bool CanStrike() const;
	void SetPhase(ECSStrikePhase NewPhase);
	/** Steers the fist toward this phase's target. */
	void Drive(float DeltaTime);
	/** Sweeps the fist's path since the last frame and delivers what it meets. */
	void Sweep();
	int32 HandIndex() const { return bRightHand ? 0 : 1; }
	/** The move's effective values (the punch tuning times the move's scales, and tired). */
	float MoveStrikeSeconds() const;
	float MoveRecoverSeconds() const;
	float MoveReach() const;
	float MoveSpeed() const;
	float MoveMass() const;
	/** The striking end (fist or foot), the limb part behind it and the limb's root. */
	FName LimbEnd() const { return MoveRow.bLeg ? KickBones[0] : HandBones[HandIndex()]; }
	FName LimbMid() const { return MoveRow.bLeg ? KickBones[1] : ForearmBones[HandIndex()]; }
	FName LimbRoot() const { return MoveRow.bLeg ? KickBones[2] : ShoulderBones[HandIndex()]; }
	/** Puts a kicking leg back on the animation. */
	void EndLeg();

	/** The row of the move under way, or the last one. */
	FCSStrikeMoveData MoveRow;
	bool bTired = false;
	/** World time the last strike ended, for the one-two. */
	double LastEndTime = -1000.0;
	/** The point between the shoulders. */
	FVector GetChestLocation() const;

	ECSStrikePhase Phase = ECSStrikePhase::None;
	float PhaseSeconds = 0.f;
	/** Starts false so the first punch is with the right hand. */
	bool bRightHand = false;
	int32 StrikeCount = 0;
	bool bLanded = false;
	bool bBlocked = false;
	float PeakReach = 0.f;
	float PeakSpeed = 0.f;
	/** The aim, fixed when the strike starts: turning the view mid-punch does not bend it. */
	FVector StrikeAim = FVector::ForwardVector;
	FVector LastHandLocation = FVector::ZeroVector;
	bool bHasLastHand = false;
	/** What this strike has already hit. */
	TArray<TWeakObjectPtr<AActor>> HitActors;
	TWeakObjectPtr<ACSCharacter> Target;
	/** Turns StrikeAim toward GetAimPointOn(target) (pitch held within MaxAimPitch); no target: leaves it. */
	void AimAtTarget();
	/** The strike starts: aims again at the target. */
	void BeginStrike();
	/** The strike is over: the fist and forearm are left moving with the body, not at the strike's speed. */
	void ReleaseArm();
	/** Out of reach of the target: moves the character toward it at PunchLungeSpeed (or faster). In reach: stops stepping in. */
	void StepIn();
	bool bSteppingIn = false;
	/** How far the step in follows the target from where it stood when the punch started, cm: a sway is followed, a dodge is not. */
	float LungeLeash = 40.f;
	/** Where the step in goes: the target's chest when the punch started (committed, so a dodge escapes it). */
	FVector LungeGoal = FVector::ZeroVector;

	/** The clip of the strike under way (null: steered through the physics body). */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Clip;
	/** The montage it plays as. */
	TWeakObjectPtr<UAnimMontage> ClipMontage;
	/** The waiting press (RequestStrike): a punch, or BufferedMove; and when it was made (world seconds). */
	bool bHasBuffered = false;
	bool bBufferedPunch = false;
	ECSStrikeMove BufferedMove = ECSStrikeMove::Jab;
	double BufferedTime = 0.0;
	/** Throws the waiting press if it is still fresh and a strike can start now; drops a stale one. */
	void TryBufferedStrike();

	/** One bit per ECSStrikeMove already warned about falling back to the procedural strike. */
	uint32 ClipFallbackWarned = 0;
	/** Logs, once per move, that the strike under way runs without its clip, and why. */
	void WarnClipFallback(const TCHAR* Why);
	/** The clip's play rate from the strike on (slower when tired). */
	float ClipRate = 1.f;
	/** The body was already reeling from a hit when the strike started: only a new hit breaks it off. */
	bool bStartedInHit = false;
	/** Extra wind-up for a clip strike thrown out of reach: the step in comes first, then the strike. */
	float StepWindupSeconds = 0.f;

public:
	/** The most a clip strike's wind-up is drawn out to step in to a target out of reach, seconds. */
	UPROPERTY(EditAnywhere, Category = "CS|Strike", meta = (ClampMin = "0", Units = "s"))
	float MaxStepWindupSeconds = 0.45f;

private:
	/** Plays Clip in ClipSlot at Rate. */
	void PlayClip(float Rate);
	/** Stops the clip, blending out over BlendOut. */
	void StopClip(float BlendOut);
	void SetClipRate(float Rate);
	/** Shows the clip on the upper body by Weight (0: the simulation). */
	void SetAnimationOverride(float Weight);
	/** The guard's share of the override (UCSGuardComponent::GetAnimationOverrideShare); 0 without a guard. */
	float GuardShare() const;

	/** How far from the grip a swung weapon starts to be swept, cm: past the fist. */
	static constexpr float ShaftStartCm = 10.f;

	/** The weapon a weapon move is swung with (decision 0029), and where its striking part was last frame. */
	TWeakObjectPtr<ACSWeapon> SwingWeapon;
	FVector LastStrikePoints[3];
	bool bHasLastStrikePoints = false;
};
