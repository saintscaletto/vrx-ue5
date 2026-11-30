// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Vegetation/VRXVegetation.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "VRXUE5.h"

namespace
{
	/** Terrain trace starts well above the highest point of the venue. */
	constexpr float TraceStartZ = 200000.0f;
	constexpr float TraceEndZ = -20000.0f;

	/**
	 * Engine primitives are 100 cm across at scale 1: the sphere is centred on its origin,
	 * the cone and the cylinder are centred vertically with their ends at +/-50 cm. All
	 * sizes below are written in centimetres and converted with this constant.
	 */
	constexpr float PrimitiveSize = 100.0f;

	float ToScale(float Centimetres)
	{
		return Centimetres / PrimitiveSize;
	}
}

AVRXVegetation::AVRXVegetation()
{
	PrimaryActorTick.bCanEverTick = false;

	// The actor itself has no transform meaning; instances carry world-space transforms.
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	TrunkComponent = CreateLayer(TEXT("Trunks"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	CanopyA = CreateLayer(TEXT("CanopyA"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	CanopyB = CreateLayer(TEXT("CanopyB"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	CanopyC = CreateLayer(TEXT("CanopyC"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	NeedleA = CreateLayer(TEXT("NeedleA"), TEXT("/Engine/BasicShapes/Cone.Cone"));
	NeedleB = CreateLayer(TEXT("NeedleB"), TEXT("/Engine/BasicShapes/Cone.Cone"));
	GrassComponent = CreateLayer(TEXT("Grass"), TEXT("/Engine/BasicShapes/Cone.Cone"));
	RockComponent = CreateLayer(TEXT("Rocks"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
}

UHierarchicalInstancedStaticMeshComponent* AVRXVegetation::CreateLayer(
	const TCHAR* Name, const TCHAR* MeshPath)
{
	UHierarchicalInstancedStaticMeshComponent* Component =
		CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Name);

	Component->SetupAttachment(GetRootComponent());

	// Instances are added at runtime, and a Static component never gets its render state
	// updated for them: they end up outside the Lumen scene and render pure black.
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(true);

	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
	{
		Component->SetStaticMesh(Mesh);
	}
	else
	{
		UE_LOG(LogVRX, Warning, TEXT("Vegetation: missing mesh %s"), MeshPath);
	}

	// Instances are scattered over a wide area, so the component must not cull them by its
	// own bounds; per-instance culling is what keeps the cost sane.
	Component->SetCullDistances(0, 0);

	return Component;
}

bool AVRXVegetation::SampleGround(const FVector2D& Point, FVector& OutLocation, float& OutSlopeDegrees) const
{
	const FVector Start(Point.X, Point.Y, TraceStartZ);
	const FVector End(Point.X, Point.Y, TraceEndZ);

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(VRXVegetationTrace), /*bTraceComplex*/ true);
	Params.bReturnPhysicalMaterial = false;

	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		return false;
	}

	OutLocation = Hit.ImpactPoint;
	// The impact normal's Z is the cosine of the slope angle.
	OutSlopeDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hit.ImpactNormal.Z, -1.0f, 1.0f)));
	return true;
}

void AVRXVegetation::AddPart(UHierarchicalInstancedStaticMeshComponent* Component,
	const FVector& Location, const FVector& Scale, float Yaw)
{
	if (Component == nullptr || Component->GetStaticMesh() == nullptr)
	{
		return;
	}

	FTransform Transform;
	Transform.SetLocation(Location);
	Transform.SetRotation(FQuat(FRotator(0.0f, Yaw, 0.0f)));
	Transform.SetScale3D(Scale);
	Component->AddInstance(Transform, /*bWorldSpace*/ true);
}

UHierarchicalInstancedStaticMeshComponent* AVRXVegetation::PickCanopy(FRandomStream& Random) const
{
	switch (Random.RandRange(0, 2))
	{
	case 0: return CanopyA;
	case 1: return CanopyB;
	default: return CanopyC;
	}
}

UHierarchicalInstancedStaticMeshComponent* AVRXVegetation::PickNeedle(FRandomStream& Random) const
{
	return Random.RandRange(0, 1) == 0 ? NeedleA : NeedleB;
}

void AVRXVegetation::PlantBroadleaf(const FVector& Base, FRandomStream& Random)
{
	// A broadleaf tree: a trunk of height H and crown radius R, with the crown built from
	// several overlapping lobes rather than one sphere, so it has an irregular outline.
	const float H = Random.FRandRange(650.0f, 1300.0f);
	const float R = Random.FRandRange(280.0f, 560.0f);
	// A trunk thin enough to look like a stem makes the crown read as a floating ball; a
	// realistic trunk is roughly 1/12 of the tree height at the base.
	const float TrunkRadius = Random.FRandRange(28.0f, 48.0f);
	const float Yaw = Random.FRandRange(0.0f, 360.0f);

	AddPart(TrunkComponent, Base + FVector(0.0f, 0.0f, H * 0.5f),
		FVector(ToScale(TrunkRadius * 2.0f), ToScale(TrunkRadius * 2.0f), ToScale(H)), Yaw);

	UHierarchicalInstancedStaticMeshComponent* Canopy = PickCanopy(Random);

	const int32 Lobes = Random.RandRange(6, 8);
	for (int32 Index = 0; Index < Lobes; ++Index)
	{
		const float Angle = Yaw + (360.0f / Lobes) * Index + Random.FRandRange(-25.0f, 25.0f);
		// Lobes overlap heavily: a crown is a mass, not a ring of separate balls.
		const float RadialOffset = R * Random.FRandRange(0.10f, 0.38f);
		const float LobeRadius = R * Random.FRandRange(0.38f, 0.58f);
		// Keep the lowest lobes below the top of the trunk so the canopy sits on it.
		const float Height = H * Random.FRandRange(0.70f, 0.95f) + LobeRadius * 0.30f;

		const FVector Offset(
			FMath::Cos(FMath::DegreesToRadians(Angle)) * RadialOffset,
			FMath::Sin(FMath::DegreesToRadians(Angle)) * RadialOffset,
			Height);

		// Slightly flattened vertically: a crown is wider than it is tall.
		AddPart(Canopy, Base + Offset,
			FVector(ToScale(LobeRadius * 2.0f), ToScale(LobeRadius * 2.0f),
				ToScale(LobeRadius * 1.7f)),
			Random.FRandRange(0.0f, 360.0f));
	}
}

void AVRXVegetation::PlantConifer(const FVector& Base, FRandomStream& Random)
{
	// A conifer: a straight trunk with three or four cone layers of decreasing radius.
	const float H = Random.FRandRange(850.0f, 1700.0f);
	const float R = Random.FRandRange(200.0f, 380.0f);
	const float TrunkRadius = Random.FRandRange(22.0f, 40.0f);
	const float Yaw = Random.FRandRange(0.0f, 360.0f);

	AddPart(TrunkComponent, Base + FVector(0.0f, 0.0f, H * 0.5f),
		FVector(ToScale(TrunkRadius * 2.0f), ToScale(TrunkRadius * 2.0f), ToScale(H)), Yaw);

	UHierarchicalInstancedStaticMeshComponent* Needle = PickNeedle(Random);

	const int32 Layers = Random.RandRange(3, 4);
	const float LayerHeight = H * 0.42f;
	for (int32 Index = 0; Index < Layers; ++Index)
	{
		const float T = static_cast<float>(Index) / static_cast<float>(FMath::Max(Layers - 1, 1));
		const float LayerRadius = R * FMath::Lerp(1.0f, 0.42f, T);
		// Cones sit on top of each other, each overlapping the one below.
		const float LayerBase = H * FMath::Lerp(0.28f, 0.78f, T);

		AddPart(Needle, Base + FVector(0.0f, 0.0f, LayerBase + LayerHeight * 0.5f),
			FVector(ToScale(LayerRadius * 2.0f), ToScale(LayerRadius * 2.0f), ToScale(LayerHeight)),
			Yaw + Random.FRandRange(-8.0f, 8.0f));
	}
}

void AVRXVegetation::PlantShrub(const FVector& Base, FRandomStream& Random)
{
	// Low scrub: a cluster of two or three small lobes sitting on the ground.
	const int32 Lobes = Random.RandRange(2, 3);
	const float R = Random.FRandRange(60.0f, 170.0f);
	const float Spread = R * 0.8f;

	for (int32 Index = 0; Index < Lobes; ++Index)
	{
		const float Angle = Random.FRandRange(0.0f, 360.0f);
		const float LobeRadius = R * Random.FRandRange(0.55f, 0.9f);

		const FVector Offset(
			FMath::Cos(FMath::DegreesToRadians(Angle)) * Spread * Random.FRandRange(0.0f, 1.0f),
			FMath::Sin(FMath::DegreesToRadians(Angle)) * Spread * Random.FRandRange(0.0f, 1.0f),
			LobeRadius * 0.75f);

		AddPart(PickCanopy(Random), Base + Offset,
			FVector(ToScale(LobeRadius * 2.0f), ToScale(LobeRadius * 2.0f), ToScale(LobeRadius * 1.5f)),
			Random.FRandRange(0.0f, 360.0f));
	}
}

void AVRXVegetation::PlantGrass(const FVector& Base, FRandomStream& Random)
{
	// Ground cover: a tuft is a squat cone. Wide and short reads as grass at a distance,
	// which is all a 2.7 km venue needs.
	const int32 Tufts = Random.RandRange(2, 4);
	for (int32 Index = 0; Index < Tufts; ++Index)
	{
		const float Height = Random.FRandRange(18.0f, 45.0f);
		const float Width = Random.FRandRange(60.0f, 130.0f);

		const FVector Offset(Random.FRandRange(-120.0f, 120.0f), Random.FRandRange(-120.0f, 120.0f),
			Height * 0.5f);

		AddPart(GrassComponent, Base + Offset, FVector(ToScale(Width), ToScale(Width), ToScale(Height)),
			Random.FRandRange(0.0f, 360.0f));
	}
}

void AVRXVegetation::PlantRock(const FVector& Base, FRandomStream& Random)
{
	const float Radius = Random.FRandRange(40.0f, 190.0f);
	AddPart(RockComponent, Base + FVector(0.0f, 0.0f, Radius * 0.45f),
		FVector(ToScale(Radius * 2.0f), ToScale(Radius * 1.7f), ToScale(Radius * 1.2f)),
		Random.FRandRange(0.0f, 360.0f));
}

void AVRXVegetation::Scatter()
{
	FRandomStream Random(RandomSeed);

	int32 Tested = 0;
	int32 Traced = 0;
	int32 Broadleaf = 0;
	int32 Conifers = 0;
	int32 Shrubs = 0;
	int32 Grass = 0;
	int32 Rocks = 0;

	for (int32 Index = 0; Index < CandidateCount; ++Index)
	{
		const FVector2D Point(
			ScatterCenter.X + Random.FRandRange(-ScatterExtent.X, ScatterExtent.X),
			ScatterCenter.Y + Random.FRandRange(-ScatterExtent.Y, ScatterExtent.Y));

		++Tested;

		FVector Location;
		float Slope = 0.0f;
		if (!SampleGround(Point, Location, Slope))
		{
			continue;
		}

		++Traced;

		// Leave the water and the immediate shoreline bare.
		if (Location.Z < WaterLevelZ + 60.0f)
		{
			continue;
		}

		// Trees need a little elevation and gentle ground; scrub and rock may creep closer
		// to the water. Without this the shoreline grows trunks in the shallows.
		const bool bInland = Location.Z > WaterLevelZ + 250.0f;
		const float Roll = Random.FRand();

		if (bInland && Slope < 12.0f && Roll < 0.36f)
		{
			if (Random.FRand() < 0.55f)
			{
				PlantConifer(Location, Random);
				++Conifers;
			}
			else
			{
				PlantBroadleaf(Location, Random);
				++Broadleaf;
			}
		}
		else if (bInland && Slope < 18.0f && Roll < 0.66f)
		{
			PlantBroadleaf(Location, Random);
			++Broadleaf;
		}
		else if (Slope < 30.0f && Roll < 0.80f)
		{
			PlantShrub(Location, Random);
			++Shrubs;
		}
		else if (Roll < 0.96f)
		{
			PlantGrass(Location, Random);
			++Grass;
		}
		else
		{
			PlantRock(Location, Random);
			++Rocks;
		}
	}

	UE_LOG(LogVRX, Log,
		TEXT("Vegetation: %d candidates, %d on terrain -> %d conifer, %d broadleaf, %d shrub, %d grass, %d rock"),
		Tested, Traced, Conifers, Broadleaf, Shrubs, Grass, Rocks);
}

void AVRXVegetation::BeginPlay()
{
	Super::BeginPlay();

	// Scatter on BeginPlay rather than in the constructor: line traces need a world.
	if (TrunkComponent && TrunkComponent->GetInstanceCount() == 0)
	{
		Scatter();
	}
}
