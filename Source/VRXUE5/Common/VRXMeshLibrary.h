// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VRXMeshLibrary.generated.h"

class UStaticMesh;

UCLASS()
class VRXUE5_API UVRXMeshLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Give an imported static mesh usable collision.
	 *
	 * glTF imports arrive with no body setup at all, so raycasts against the venue
	 * terrain miss and anything that wants to sit on the ground (vegetation, the vessel,
	 * lidar) has nothing to hit. Complex-as-simple uses the render triangles, which is
	 * exact and needs no separate collision build.
	 */
	UFUNCTION(BlueprintCallable, Category = "VRX|Mesh")
	static bool EnableComplexCollision(UStaticMesh* Mesh);

	/** True when the mesh has a body setup that can be hit by traces. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Mesh")
	static bool HasCollision(UStaticMesh* Mesh);
};
