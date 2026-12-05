#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CSWeaponComponent.generated.h"

class ACSCharacter;
class ACSWeapon;

/** What a press of the weapon key comes to (UCSWeaponComponent::ResolveKey). */
enum class ECSWeaponKeyResult : uint8
{
	None,
	/** A tap: pick up, or draw or put away. */
	Interact,
	/** Held HoldSeconds: drop. */
	Drop,
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FCSWeaponChanged, ACSCharacter* /* Fighter */, ACSWeapon* /* Weapon now carried, or null */);

/**
 * The weapon a fighter carries (decision 0029): at most one, held in the right hand or put away at the
 * right hip. Three ways to get one: given (a run hands it out: Give), picked up (Interact near a loose
 * weapon), and drawn or put away (Interact with none in reach: ToggleDraw). Drop lets it go.
 *
 * A weapon never comes loose by itself: a knockdown, a ragdoll and a get-up keep it. Changes are
 * refused (false, nothing changes) during a strike, while ragdolled and while getting up.
 */
UCLASS(ClassGroup = CS, meta = (BlueprintSpawnableComponent))
class CSCHARACTER_API UCSWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCSWeaponComponent();

	/** The weapon carried, held or put away; null when none. */
	ACSWeapon* GetWeapon() const { return Weapon.Get(); }

	/** The weapon in the hand; null when none or put away. */
	ACSWeapon* GetHeldWeapon() const;

	/**
	 * Takes Weapon, which must be loose: held when bHeld, else put away. A weapon already carried is
	 * dropped first. Not refused by a strike or being down: a run gives weapons out at its start.
	 */
	bool Give(ACSWeapon* InWeapon, bool bHeld);

	/** Held to put away, or put away to held. */
	bool ToggleDraw();

	/** Lets the carried weapon fall from the hand (or hip) with its velocity. */
	bool Drop();

	/** The nearest loose weapon within PickupRange and within PickupAngle of where the fighter faces; null when none. */
	ACSWeapon* FindPickup() const;

	/** The weapon key: pick up FindPickup (dropping the one carried), or else ToggleDraw. */
	bool Interact();

	/** Lets go of the weapon without dropping it anywhere (a reset takes it from here). */
	void Release();

	/**
	 * The weapon key (decision 0029): one key on both devices, because the gamepad has only one free
	 * button. A tap (released within HoldSeconds) is Interact, on release; held for HoldSeconds it is
	 * Drop, once, and its release then does nothing.
	 */
	void PressKey();
	void ReleaseKey();

	/** How long the weapon key is held to drop, seconds. */
	static constexpr double HoldSeconds = 0.5;

	/** What the weapon key comes to: bDown while held, bDropped once the hold has dropped, after HeldSeconds. */
	static ECSWeaponKeyResult ResolveKey(bool bDown, bool bDropped, double HeldSeconds);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Cm from the fighter's feet to a weapon's middle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon", meta = (ClampMin = "0", Units = "cm"))
	float PickupRange = 150.f;

	/** Degrees either side of the fighter's facing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CS|Weapon", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float PickupAngle = 70.f;

	/** Every change of what a fighter carries, in any world. */
	static FCSWeaponChanged OnWeaponChanged;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	ACSCharacter* GetCharacter() const;
	/** Not mid-strike, not ragdolled, not getting up. */
	bool CanChange() const;
	FVector HandVelocity() const;
	void Changed();

	TWeakObjectPtr<ACSWeapon> Weapon;
	bool bKeyDown = false;
	bool bKeyDropped = false;
	double KeyDownTime = 0.0;
};
