// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VRXVegetation.generated.h"

class UHierarchicalInstancedStaticMeshComponent;

/**
 * Procedural vegetation for the Sydney Regatta scene.
 *
 * The Gazebo venue models its trees as intersecting camera-facing quads with alpha
 * cut-outs, which import into Unreal as opaque cards, so they are excluded and the
 * scene is vegetated from code instead.
 *
 * A tree is not one primitive: it is a trunk plus several overlapping canopy lobes,
 * and a conifer is a trunk plus stacked cones, so the silhouette reads as a tree
 * rather than a sphere on a stick. Everything is drawn through hierarchical
 * instancing (a handful of draw calls for thousands of parts) and placed by
 * raycasting against the terrain, so nothing floats or sinks.
 *
 * The meshes are still engine primitives. The geometry is composed to look right from
 * the distances the simulator is viewed at; swapping in authored models means changing
 * the mesh paths in CreateLayer() and the layout in PlantBroadleaf/PlantConifer.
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
	FVector2D ScatterExtent = FVector2D(70000.0, 70000.0);

	/** How many candidate points to test. Only points that pass the filters are planted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	int32 CandidateCount = 9000;

	/** Water plane height, in centimetres. Anything at or below it is left bare. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	float WaterLevelZ = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Vegetation")
	int32 RandomSeed = 20261130;

	/** Trunks: tapered cylinders. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> TrunkComponent;

	/** Canopy lobes, three tints so a forest is not one flat green. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> CanopyA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> CanopyB;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> CanopyC;

	/** Conifer cone layers, two tints. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> NeedleA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> NeedleB;

	/** Low ground cover. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> GrassComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Vegetation")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RockComponent;

private:
	UHierarchicalInstancedStaticMeshComponent* CreateLayer(const TCHAR* Name, const TCHAR* MeshPath);
	UHierarchicalInstancedStaticMeshComponent* PickCanopy(FRandomStream& Random) const;
	UHierarchicalInstancedStaticMeshComponent* PickNeedle(FRandomStream& Random) const;

	void PlantBroadleaf(const FVector& Base, FRandomStream& Random);
	void PlantConifer(const FVector& Base, FRandomStream& Random);
	void PlantShrub(const FVector& Base, FRandomStream& Random);
	void PlantGrass(const FVector& Base, FRandomStream& Random);
	void PlantRock(const FVector& Base, FRandomStream& Random);

	void AddPart(UHierarchicalInstancedStaticMeshComponent* Component, const FVector& Location,
		const FVector& Scale, float Yaw);

	bool SampleGround(const FVector2D& Point, FVector& OutLocation, float& OutSlopeDegrees) const;
};
