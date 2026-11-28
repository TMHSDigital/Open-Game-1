#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CSDamageComponent.generated.h"

class UCSMovementTuning;
class USkinnedMeshComponent;

/**
 * Damage per body part of a CS character, shown as bruising (decision 0027). Decision 0021 asked
 * for damage to have a place to live, per body part; this is it.
 *
 * A body part is one body of the character's physics asset (head, the spine bodies, each upper
 * arm, forearm, hand, thigh, calf and foot). Every contact hit that lands (UCSPhysicsBodyComponent::
 * ReceiveContact) adds the velocity change it gave the character over BruiseFullSpeed to the body it
 * struck, up to 1: two hits on an arm leave it darker than one. Damage only builds up; it clears
 * when the character is replaced (a playground reset or a new round spawns fresh characters) or on
 * ResetDamage. It changes nothing about play yet: movement and strike power may read it later.
 *
 * Shown through the mesh's vertex colours: each vertex gets 1 minus the damage of the bodies its
 * bones belong to, weighted by its skin weights, so a bruise follows the arm and fades across the
 * elbow instead of stopping at a hard line. The skin material (M_BaseCharacterSkin) darkens toward
 * red, then purple, as that falls. Applied to every skinned mesh of the owner that uses the
 * character's mesh (the body and the first-person body). Reading skin weights at runtime needs the
 * mesh's CPU access on (import_base_character.py sets it); without it the damage is still kept and
 * a warning is logged once.
 *
 * Bruises can be hidden for everyone (SetBruisesShown, the Show bruises setting); the damage is
 * still kept and shows again when they are turned back on.
 */
UCLASS(ClassGroup = CS, meta = (BlueprintSpawnableComponent))
class CSCHARACTER_API UCSDamageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCSDamageComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Adds a landed hit to BodyBone (a body of the physics asset): VelocityChange (cm/s) over BruiseFullSpeed. */
	UFUNCTION(BlueprintCallable, Category = "CS|Damage")
	void AddHit(FName BodyBone, float VelocityChange);

	/** Damage of BodyBone, 0 (none) to 1 (fully bruised). */
	UFUNCTION(BlueprintPure, Category = "CS|Damage")
	float GetDamage(FName BodyBone) const;

	/** Number of hits that have landed on BodyBone. */
	UFUNCTION(BlueprintPure, Category = "CS|Damage")
	int32 GetHitCount(FName BodyBone) const;

	/** Clears all damage and its bruises. */
	UFUNCTION(BlueprintCallable, Category = "CS|Damage")
	void ResetDamage();

	/** Shows or hides bruises on every character (damage is kept either way). */
	static void SetBruisesShown(bool bShown);
	static bool AreBruisesShown() { return bBruisesShown; }

	/**
	 * The vertex colour value written for Vertex of LOD 0 (1 = unhurt, lower = more bruised), from
	 * the current damage; 1 when the skin weights cannot be read. For tests.
	 */
	float GetVertexValue(int32 Vertex) const;

	/** The vertex of LOD 0 whose skin weight on BodyBone is the largest, or INDEX_NONE. For tests. */
	int32 FindVertexMostOn(FName BodyBone) const;

	/** Whether the skin weights could be read, so bruises can show. */
	bool CanShowBruises() const;

	/** The share of a hit's velocity change (cm/s) that one hit adds: VelocityChange over BruiseFullSpeed. */
	static float DamageForHit(float VelocityChange, float BruiseFullSpeed);

private:
	/** For each vertex, up to four bodies (index into Bodies) and their weights (0 to 255, summing to 255). */
	struct FVertexBodies
	{
		uint8 Body[4] = {0, 0, 0, 0};
		uint8 Weight[4] = {0, 0, 0, 0};
	};
	struct FLodMap
	{
		TArray<FVertexBodies> Vertices;
	};

	const UCSMovementTuning& GetTuning() const;
	USkinnedMeshComponent* GetBodyMesh() const;
	/** Builds Bodies and LodMaps from the body mesh's skin weights and physics asset, once. */
	void BuildMaps() const;
	float ValueFor(const FVertexBodies& V) const;
	/** Writes the bruises (or clears them) on every skinned mesh of the owner that uses the body mesh's asset. */
	void Refresh();

	static bool bBruisesShown;

	TMap<FName, float> Damage;
	TMap<FName, int32> Hits;

	mutable bool bMapsBuilt = false;
	mutable bool bWarnedNoWeights = false;
	mutable TArray<FName> Bodies;
	mutable TArray<FLodMap> LodMaps;
};
