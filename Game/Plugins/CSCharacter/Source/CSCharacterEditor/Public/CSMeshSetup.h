#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CSMeshSetup.generated.h"

class UMaterialInterface;
class USkeletalMesh;

/**
 * Skeletal mesh settings that editor Python cannot reach (the LOD settings are not exposed to
 * scripts, and edits of the material slot list do not stick), for the import scripts.
 */
UCLASS()
class CSCHARACTEREDITOR_API UCSMeshSetup : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Turns Allow CPU Access on or off for every LOD of Mesh, so its skin weights stay readable at
	 * runtime in a packaged game (bruises read them, UCSDamageComponent). Rebuilds the mesh's render
	 * data when it changes and marks it dirty; the caller saves it. Returns false when Mesh is null.
	 */
	UFUNCTION(BlueprintCallable, Category = "CS|Editor")
	static bool SetAllowCPUAccess(USkeletalMesh* Mesh, bool bAllow);

	/**
	 * Puts Material on every material slot of Mesh (Python edits of the slot list do not stick).
	 * Marks the mesh dirty; the caller saves it. Returns false when Mesh or Material is null.
	 */
	UFUNCTION(BlueprintCallable, Category = "CS|Editor")
	static bool SetAllSlotMaterials(USkeletalMesh* Mesh, UMaterialInterface* Material);

	/** Whether every LOD of Mesh has Allow CPU Access on. */
	UFUNCTION(BlueprintCallable, Category = "CS|Editor")
	static bool GetAllowCPUAccess(const USkeletalMesh* Mesh);
};
