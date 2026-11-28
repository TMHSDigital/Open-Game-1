#include "CSMeshSetup.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Materials/MaterialInterface.h"

bool UCSMeshSetup::SetAllowCPUAccess(USkeletalMesh* Mesh, bool bAllow)
{
	if (!Mesh)
	{
		UE_LOG(LogTemp, Error, TEXT("UCSMeshSetup: no mesh"));
		return false;
	}
	bool bChanged = false;
	for (int32 Lod = 0; Lod < Mesh->GetLODNum(); ++Lod)
	{
		FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(Lod);
		if (Info && Info->bAllowCPUAccess != bAllow)
		{
			if (!bChanged)
			{
				Mesh->Modify();
			}
			Info->bAllowCPUAccess = bAllow;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
	}
	return true;
}

bool UCSMeshSetup::SetAllSlotMaterials(USkeletalMesh* Mesh, UMaterialInterface* Material)
{
	if (!Mesh || !Material)
	{
		UE_LOG(LogTemp, Error, TEXT("UCSMeshSetup: no mesh or no material"));
		return false;
	}
	Mesh->Modify();
	for (FSkeletalMaterial& Slot : Mesh->GetMaterials())
	{
		Slot.MaterialInterface = Material;
	}
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return true;
}

bool UCSMeshSetup::GetAllowCPUAccess(const USkeletalMesh* Mesh)
{
	if (!Mesh || Mesh->GetLODNum() == 0)
	{
		return false;
	}
	for (int32 Lod = 0; Lod < Mesh->GetLODNum(); ++Lod)
	{
		const FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(Lod);
		if (!Info || !Info->bAllowCPUAccess)
		{
			return false;
		}
	}
	return true;
}
