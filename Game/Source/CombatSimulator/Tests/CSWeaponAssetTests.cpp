// Checks the weapon meshes made by Art/ThirdParty/MeleeWeaponsPack/export_weapons.py and imported by
// Game/Content/Python/import_weapons.py (decisions 0028, 0029).
// Run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Weapons

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

namespace CSWeaponAssetTests
{
	const TCHAR* Names[] = {TEXT("RustyPipe"), TEXT("NailBat"), TEXT("Hammer"), TEXT("Crowbar"), TEXT("TireIron"), TEXT("PoliceBaton")};
	const TCHAR* Regenerate = TEXT(" (missing or stale: run export_weapons.py, then Game/Content/Python/import_weapons.py)");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponMeshesLoadTest, "CombatSimulator.CS.Weapons.MeshesLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSWeaponMeshesLoadTest::RunTest(const FString& Parameters)
{
	using namespace CSWeaponAssetTests;
	for (const TCHAR* Name : Names)
	{
		const FString Path = FString::Printf(TEXT("/Game/ThirdParty/MeleeWeaponsPack/%s/SM_Weapon_%s.SM_Weapon_%s"), Name, Name, Name);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!TestNotNull(FString::Printf(TEXT("%s exists%s"), Name, Regenerate), Mesh))
		{
			continue;
		}
		const UBodySetup* Body = Mesh->GetBodySetup();
		TestTrue(FString::Printf(TEXT("%s has simple collision"), Name), Body && Body->AggGeom.GetElementCount() > 0);
		const FBox Box = Mesh->GetBoundingBox();
		const double Length = Box.Max.X - Box.Min.X;
		TestTrue(FString::Printf(TEXT("%s is 25 to 110 cm long along X (%.1f)"), Name, Length), Length >= 25.0 && Length <= 110.0);
		// The grip is the origin, 7 cm in from the handle end: the handle end is just behind it.
		TestTrue(FString::Printf(TEXT("%s pivot at the grip (min X %.1f)"), Name, Box.Min.X), Box.Min.X <= 0.0 && Box.Min.X >= -15.0);
		TestTrue(FString::Printf(TEXT("%s head along +X"), Name), Box.Max.X > 10.0);
		TestTrue(FString::Printf(TEXT("%s has a material"), Name), Mesh->GetStaticMaterials().Num() > 0 && Mesh->GetMaterial(0) != nullptr);
	}
	return true;
}

#endif
