// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VRXVegetation.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** One scattering band: how many of a species to place and how big they may get. */
USTRUCT()
struct FVRXVegetationSpecies
{
	GENERATED_BODY()

	/** Instanced mesh component that receives this species' instances. */
	UPROPERTY()
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Component;

	UPROPERTY()
	int32 Count = 0;

	UPROPERTY()
	float MinScale = 0.8f;

	UPROPERTY()
	float MaxScale = 1.4f;

	/** Minimum ground height above the water plane for this species to be planted. */
	UPROPERTY()
	float MinGroundZ = 50.0f;

	/** Maximum terrain slope in degrees this species tolerates. */
	UPROPERTY()
	float MaxSlopeDegrees = 20.0f;
};

/**
 * Procedural vegetation for the Sydney Regatta scene.
 *
 * The Gazebo venue models its trees as intersecting camera-facing quads with alpha
 * cut-outs, which import into Unreal as opaque cards. Those are excluded, and the
 * scene is vegetated here instead, from real geometry: conifers, broadleaf trees and
 * low scrub, scattered with hierarchical instancing so thousands of instances cost a
 * handful of draw calls.
 *
 * Placement raycasts against the terrain, so nothing floats or sinks, and rejects
 * points that are too close to the water line or too steep. The meshes are engine
 * primitives for now -- real 3D, but placeholder-grade -- and the species table is
 * the seam where authored assets get swapped in later.
 */
UCLASS()
class VRXUE5_API AVRXVegetation : public AActor
{
	GENERATED_BODY()

public:
	AVRXVegetation();

	virtual void BeginPlay() override;

	/** Populate the vegetation. Called after materials are assigned. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Vegetation")
	void Scatter();

	/** Rectangle to vegetate, in world centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	FVector2D ScatterCenter = FVector2D(-53000.0, 20000.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	FVector2D ScatterExtent = FVector2D(60000.0, 60000.0);

	/** How many candidate points to test. Only points that pass the filters are planted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	int32 CandidateCount = 5000;

	/** Water plane height, in centimetres. Anything at or below it is left bare. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	float WaterLevelZ = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	int32 RandomSeed = 20261130;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> ConiferComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BroadleafComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> TrunkComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> ScrubComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RockComponent;

private:
	UHierarchicalInstancedStaticMeshComponent* CreateLayer(
		const TCHAR* Name, const TCHAR* MeshPath, float CollisionRadius);

	void PlantSpecies(const FVRXVegetationSpecies& Species, const TArray<FVector>& GroundPoints,
		FRandomStream& Random, bool bAddTrunk);

	/** Sample terrain height and slope with a downward trace. */
	bool SampleGround(const FVector2D& Point, FVector& OutLocation, float& OutSlopeDegrees) const;
};
