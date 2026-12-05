#include "CSWeaponComponent.h"

#include "CSCharacter.h"
#include "CSPhysicsBodyComponent.h"
#include "CSStrikeComponent.h"
#include "CSWeapon.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"

FCSWeaponChanged UCSWeaponComponent::OnWeaponChanged;

UCSWeaponComponent::UCSWeaponComponent()
{
	// Ticks only while the weapon key is held, to drop at HoldSeconds.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

ACSCharacter* UCSWeaponComponent::GetCharacter() const
{
	return Cast<ACSCharacter>(GetOwner());
}

ACSWeapon* UCSWeaponComponent::GetHeldWeapon() const
{
	ACSWeapon* W = Weapon.Get();
	return W && W->GetState() == ECSWeaponState::Held ? W : nullptr;
}

bool UCSWeaponComponent::CanChange() const
{
	const ACSCharacter* C = GetCharacter();
	if (!C || C->IsRagdolled())
	{
		return false;
	}
	if (const UCSPhysicsBodyComponent* Body = C->GetPhysicsBody(); Body && Body->IsGettingUp())
	{
		return false;
	}
	if (const UCSStrikeComponent* Strike = C->GetStrike(); Strike && Strike->GetPhase() != ECSStrikePhase::None)
	{
		return false;
	}
	return true;
}

FVector UCSWeaponComponent::HandVelocity() const
{
	const ACSCharacter* C = GetCharacter();
	const USkeletalMeshComponent* Mesh = C ? C->GetMesh() : nullptr;
	if (Mesh && Mesh->GetBodyInstance(TEXT("hand_r")) && Mesh->GetBodyInstance(TEXT("hand_r"))->IsInstanceSimulatingPhysics())
	{
		return Mesh->GetPhysicsLinearVelocity(TEXT("hand_r"));
	}
	return C ? C->GetVelocity() : FVector::ZeroVector;
}

void UCSWeaponComponent::Changed()
{
	OnWeaponChanged.Broadcast(GetCharacter(), Weapon.Get());
}

bool UCSWeaponComponent::Give(ACSWeapon* InWeapon, bool bHeld)
{
	ACSCharacter* C = GetCharacter();
	if (!C || !InWeapon || InWeapon->GetState() != ECSWeaponState::Loose || InWeapon->IsActorBeingDestroyed())
	{
		return false;
	}
	if (ACSWeapon* Old = Weapon.Get())
	{
		Old->SetLoose(HandVelocity());
	}
	Weapon = InWeapon;
	if (bHeld)
	{
		InWeapon->SetHeld(C);
	}
	else
	{
		InWeapon->SetStowed(C);
	}
	Changed();
	return true;
}

bool UCSWeaponComponent::ToggleDraw()
{
	ACSWeapon* W = Weapon.Get();
	if (!W || !CanChange())
	{
		return false;
	}
	if (W->GetState() == ECSWeaponState::Held)
	{
		W->SetStowed(GetCharacter());
	}
	else
	{
		W->SetHeld(GetCharacter());
	}
	Changed();
	return true;
}

bool UCSWeaponComponent::Drop()
{
	ACSWeapon* W = Weapon.Get();
	if (!W || !CanChange())
	{
		return false;
	}
	Weapon = nullptr;
	W->SetLoose(HandVelocity());
	Changed();
	return true;
}

ACSWeapon* UCSWeaponComponent::FindPickup() const
{
	const ACSCharacter* C = GetCharacter();
	if (!C || !GetWorld())
	{
		return nullptr;
	}
	const FVector Feet = C->GetActorLocation();
	const FVector Facing = C->GetActorForwardVector().GetSafeNormal2D();
	const float MinCos = FMath::Cos(FMath::DegreesToRadians(PickupAngle));
	ACSWeapon* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();
	for (TActorIterator<ACSWeapon> It(GetWorld()); It; ++It)
	{
		ACSWeapon* W = *It;
		if (W->IsActorBeingDestroyed() || W->GetState() != ECSWeaponState::Loose)
		{
			continue;
		}
		const FVector Middle = W->GetMeshComponent()->Bounds.Origin;
		const FVector To = Middle - Feet;
		const float Dist = To.Size2D();
		if (Dist > PickupRange || Dist >= BestDist)
		{
			continue;
		}
		if (Dist > 1.f && FVector::DotProduct(To.GetSafeNormal2D(), Facing) < MinCos)
		{
			continue;
		}
		Best = W;
		BestDist = Dist;
	}
	return Best;
}

bool UCSWeaponComponent::Interact()
{
	if (!CanChange())
	{
		return false;
	}
	if (ACSWeapon* Found = FindPickup())
	{
		return Give(Found, true);
	}
	return ToggleDraw();
}

void UCSWeaponComponent::Release()
{
	if (Weapon.IsValid())
	{
		Weapon = nullptr;
		Changed();
	}
}

ECSWeaponKeyResult UCSWeaponComponent::ResolveKey(bool bDown, bool bDropped, double HeldSeconds)
{
	if (bDropped)
	{
		return ECSWeaponKeyResult::None;
	}
	if (HeldSeconds >= HoldSeconds)
	{
		return ECSWeaponKeyResult::Drop;
	}
	return bDown ? ECSWeaponKeyResult::None : ECSWeaponKeyResult::Interact;
}

void UCSWeaponComponent::PressKey()
{
	bKeyDown = true;
	bKeyDropped = false;
	KeyDownTime = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	SetComponentTickEnabled(true);
}

void UCSWeaponComponent::ReleaseKey()
{
	if (!bKeyDown)
	{
		return;
	}
	const double Held = GetWorld() ? GetWorld()->GetRealTimeSeconds() - KeyDownTime : 0.0;
	const ECSWeaponKeyResult Result = ResolveKey(false, bKeyDropped, Held);
	bKeyDown = false;
	SetComponentTickEnabled(false);
	if (Result == ECSWeaponKeyResult::Interact)
	{
		Interact();
	}
	else if (Result == ECSWeaponKeyResult::Drop)
	{
		Drop();
	}
}

void UCSWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bKeyDown || !GetWorld())
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (ResolveKey(true, bKeyDropped, GetWorld()->GetRealTimeSeconds() - KeyDownTime) == ECSWeaponKeyResult::Drop)
	{
		bKeyDropped = true;
		Drop();
	}
}

void UCSWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The fighter is going away holding a weapon (a reset destroys it after ResetAll has taken the
	// weapons back; anything else): the weapon is left lying where it is.
	if (ACSWeapon* W = Weapon.Get(); W && !W->IsActorBeingDestroyed())
	{
		W->SetLoose(FVector::ZeroVector);
	}
	Weapon = nullptr;
	Super::EndPlay(EndPlayReason);
}
