#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CSWeapon.generated.h"

class ACSCharacter;
class UStaticMeshComponent;
class USkeletalMeshComponent;

/**
 * One weapon as data (decisions 0028, 0029): its mesh, the part of it that hits, its weight and how
 * it scales the weapon moves. The six are rows of one table (All), as the strike moves are
 * (FCSStrikeMoveData): the run setup's choices, the pickups and the strike component read the same
 * rows. Lengths come from Art/ThirdParty/MeleeWeaponsPack/weapons.json (export_weapons.py), measured
 * along the weapon's +X from the grip.
 */
USTRUCT(BlueprintType)
struct CSCHARACTER_API FCSWeaponData
{
	GENERATED_BODY()

	/** "rusty_pipe". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon")
	FName Id;

	/** "Rusty pipe". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon")
	FText DisplayName;

	/** The static mesh: pivot at the grip, +X from the grip to the head. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath Mesh;

	/** The part that hits: from StrikeStart to StrikeEnd along +X from the grip, cm, at StrikeRadius. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon", meta = (Units = "cm"))
	float StrikeStart = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon", meta = (Units = "cm"))
	float StrikeEnd = 45.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon", meta = (Units = "cm"))
	float StrikeRadius = 5.f;

	/** What it weighs loose, kg. Hits are set by EffectiveMassScale, not by this. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon", meta = (Units = "kg"))
	float MassKg = 1.f;

	/** Times the weapon moves' speed, effective mass and stamina cost. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon")
	float SpeedScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon")
	float EffectiveMassScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon")
	float StaminaScale = 1.f;

	/** Every weapon, the pipe first; the run setup's weapon choices are 1 + an index into it. */
	static const TArray<FCSWeaponData>& All();

	/** The row with Id, or null. */
	static const FCSWeaponData* Find(FName Id);

	/** A run setup's choice: 0 is none, 1 to All().Num() a weapon. Null for none or out of range. */
	static const FCSWeaponData* FromChoice(int32 Choice);
};

/** Where a weapon is. */
UENUM(BlueprintType)
enum class ECSWeaponState : uint8
{
	/** In a fighter's right hand. */
	Held,
	/** Put away at a fighter's right hip. */
	Stowed,
	/** On its own in the world, simulating; can be picked up. */
	Loose,
};

/**
 * A weapon in the world (decision 0029). Loose, it is a simulated prop that can be picked up.
 * Held or stowed, it has no collision and no physics (a held weapon's hits come from the strike
 * component's sweep of its striking part, as a fist's do), and it is placed every frame after the
 * holder's pose: in the hand by ComputeGrip, the same rule the clip previews use
 * (build_strikes.py grip_matrix), or at the right hip by ComputeStow. A fighter's weapon is managed by
 * its UCSWeaponComponent, which is the only caller of SetHeld, SetStowed and SetLoose.
 *
 * A weapon placed in a map remembers where it lay and goes back there on a playground reset; one
 * spawned at runtime (Spawn: a run's weapons) is destroyed by the reset (ResetAll).
 */
UCLASS()
class CSCHARACTER_API ACSWeapon : public AActor
{
	GENERATED_BODY()

public:
	ACSWeapon();

	/** Spawns Data as a loose weapon at Transform (the grip's place). Null without a world or mesh. */
	static ACSWeapon* Spawn(UWorld* World, const FCSWeaponData& Data, const FTransform& Transform);

	/**
	 * Every weapon in World after a playground reset: let go by its holder, then a spawned one is
	 * destroyed and a map's goes back to where it lay. Returns how many were destroyed.
	 */
	static int32 ResetAll(UWorld* World);

	/** Which weapon this is; set before it is spawned (Spawn) or in the map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon")
	FName WeaponId = TEXT("rusty_pipe");

	const FCSWeaponData& GetData() const;
	ECSWeaponState GetState() const { return State; }
	ACSCharacter* GetHolder() const { return Holder.Get(); }
	UStaticMeshComponent* GetMeshComponent() const { return MeshComponent; }

	/** The striking part's two ends, world space: StrikeStart and StrikeEnd along the weapon's +X. */
	void GetStrikeSegment(FVector& OutStart, FVector& OutEnd) const;

	/**
	 * Where a held weapon's grip goes, from the posed right hand of Mesh: the shaft along the knuckle
	 * line (pinky to index) tipped GripTiltDeg toward where the knuckles point, GripPalmwardCm inside
	 * the fist from the knuckles. Identity when the bones are missing.
	 */
	static FTransform ComputeGrip(const USkeletalMeshComponent& Mesh);

	/** Where a stowed weapon hangs: outside the right thigh, head down along it. */
	static FTransform ComputeStow(const USkeletalMeshComponent& Mesh);

	static constexpr float GripTiltDeg = 45.f;
	static constexpr float GripPalmwardCm = 2.5f;

	/** Only UCSWeaponComponent changes the state. */
	void SetHeld(ACSCharacter* InHolder);
	void SetStowed(ACSCharacter* InHolder);
	void SetLoose(const FVector& Velocity);

	/**
	 * A weapon let go from a hand passes through bodies (capsules and physics bodies) until it is
	 * clear of the fighter that let it go, or ClearHolderMaxSeconds at most. Let go at the grip it
	 * starts inside the hand, arm and legs, and the physics would push it out hard enough to throw it
	 * metres away. Checked every ClearHolderCheckSeconds.
	 */
	static constexpr float ClearHolderMaxSeconds = 10.f;
	static constexpr float ClearHolderCheckSeconds = 0.05f;

	/** Whether a box (a weapon's bounds) is clear of a fighter's capsule, by Margin cm. */
	static bool IsClearOf(const FBox& Box, const FVector& CapsuleCentre, float Radius, float HalfHeight, float Margin);

	/** Whether this loose weapon still passes through bodies after leaving a hand, until it is clear of the fighter. */
	bool IsClearingHolder() const { return ClearHolderTimer.IsValid(); }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	void ApplyMesh();
	void FollowHolder();

	UPROPERTY(VisibleAnywhere, Category = "CS|Weapon")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	ECSWeaponState State = ECSWeaponState::Loose;
	TWeakObjectPtr<ACSCharacter> Holder;
	/** Spawned at runtime (destroyed on a reset), not placed in a map (sent home). */
	bool bSpawned = false;
	FTransform Home;
	FTimerHandle ClearHolderTimer;
	TWeakObjectPtr<ACSCharacter> ClearingFrom;
	double ClearingSince = 0.0;
	void CheckClearOfHolder();
	void RestoreBodyCollision();
};
