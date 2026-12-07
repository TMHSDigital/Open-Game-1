// Checks the weapon meshes made by Art/ThirdParty/MeleeWeaponsPack/export_weapons.py and imported by
// Game/Content/Python/import_weapons.py (decisions 0028, 0029).
// Run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Weapons

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionUtils.h"
#include "Materials/MaterialInstanceConstant.h"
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

#if WITH_EDITOR
// M_Weapon is compiled with its parameters' default textures: one whose compression does not suit
// its sampler type ("Sampler type is Normal, should be Color") fails the material, and a cooked game
// draws every weapon with the engine's default material (issue #151). The instances' own textures
// must suit the samplers too.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponMaterialSamplersTest, "CombatSimulator.CS.Weapons.MaterialSamplers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSWeaponMaterialSamplersTest::RunTest(const FString& Parameters)
{
	using namespace CSWeaponAssetTests;
	UMaterial* Parent = LoadObject<UMaterial>(nullptr, TEXT("/Game/ThirdParty/MeleeWeaponsPack/M_Weapon.M_Weapon"));
	if (!TestNotNull(FString::Printf(TEXT("M_Weapon exists%s"), Regenerate), Parent))
	{
		return true;
	}
	TMap<FName, EMaterialSamplerType> Samplers;
	for (const TObjectPtr<UMaterialExpression>& Expression : Parent->GetExpressions())
	{
		const UMaterialExpressionTextureSampleParameter2D* Param = Cast<UMaterialExpressionTextureSampleParameter2D>(Expression);
		if (!Param)
		{
			continue;
		}
		Samplers.Add(Param->ParameterName, Param->SamplerType);
		TestNotNull(FString::Printf(TEXT("%s has a default texture"), *Param->ParameterName.ToString()), Param->Texture.Get());
		if (Param->Texture)
		{
			TestEqual(FString::Printf(TEXT("%s: the default texture %s suits the sampler type"), *Param->ParameterName.ToString(), *Param->Texture->GetName()),
				int32(MaterialExpressionUtils::GetSamplerTypeForTexture(Param->Texture)), int32(Param->SamplerType));
		}
	}
	TestEqual(TEXT("M_Weapon has four texture parameters"), Samplers.Num(), 4);
	for (const TCHAR* Name : Names)
	{
		const FString Path = FString::Printf(TEXT("/Game/ThirdParty/MeleeWeaponsPack/%s/MI_Weapon_%s.MI_Weapon_%s"), Name, Name, Name);
		UMaterialInstanceConstant* Instance = LoadObject<UMaterialInstanceConstant>(nullptr, *Path);
		if (!TestNotNull(FString::Printf(TEXT("MI_Weapon_%s exists%s"), Name, Regenerate), Instance))
		{
			continue;
		}
		for (const FTextureParameterValue& Value : Instance->TextureParameterValues)
		{
			const EMaterialSamplerType* Sampler = Samplers.Find(Value.ParameterInfo.Name);
			if (Sampler && Value.ParameterValue)
			{
				TestEqual(FString::Printf(TEXT("MI_Weapon_%s %s: %s suits the sampler type"), Name, *Value.ParameterInfo.Name.ToString(), *Value.ParameterValue->GetName()),
					int32(MaterialExpressionUtils::GetSamplerTypeForTexture(Value.ParameterValue)), int32(*Sampler));
			}
		}
	}
	return true;
}
#endif

#endif
