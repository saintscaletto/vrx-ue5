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
}

AVRXVegetation::AVRXVegetation()
{
	PrimaryActorTick.bCanEverTick = false;

	// The actor itself has no transform meaning; instances carry world-space transforms.
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	ConiferComponent = CreateLayer(TEXT("Conifers"), TEXT("/Engine/BasicShapes/Cone.Cone"), 200.0f);
	BroadleafComponent = CreateLayer(TEXT("Broadleaf"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), 250.0f);
	TrunkComponent = CreateLayer(TEXT("Trunks"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), 60.0f);
	ScrubComponent = CreateLayer(TEXT("Scrub"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), 120.0f);
	RockComponent = CreateLayer(TEXT("Rocks"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), 150.0f);
}

UHierarchicalInstancedStaticMeshComponent* AVRXVegetation::CreateLayer(
	const TCHAR* Name, const TCHAR* MeshPath, float CollisionRadius)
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

	// Instances are scattered over a wide area, so the component must not cull them by
	// its own bounds; per-instance culling is what keeps the cost sane.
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

void AVRXVegetation::PlantSpecies(const FVRXVegetationSpecies& Species, const TArray<FVector>& GroundPoints,
	FRandomStream& Random, bool bAddTrunk)
{
	if (Species.Component == nullptr || GroundPoints.Num() == 0)
	{
		return;
	}

	int32 Planted = 0;
	const int32 Quota = FMath::Min(Species.Count, GroundPoints.Num());

	// GroundPoints is already shuffled, so taking the first N is an even spread.
	for (int32 Index = 0; Index < Quota; ++Index)
	{
		const FVector& Base = GroundPoints[Index];
		const float Scale = Random.FRandRange(Species.MinScale, Species.MaxScale);
		const float Yaw = Random.FRandRange(0.0f, 360.0f);

		// Sphere and cone primitives are 100 cm across, so half-height is 50 * scale.
		const float HalfHeight = 50.0f * Scale;

		FTransform Transform;
		Transform.SetLocation(Base + FVector(0.0f, 0.0f, HalfHeight));
		Transform.SetRotation(FQuat(FRotator(0.0f, Yaw, 0.0f)));
		// Slight non-uniform scale keeps canopies from reading as identical spheres.
		Transform.SetScale3D(FVector(Scale * Random.FRandRange(0.85f, 1.15f),
			Scale * Random.FRandRange(0.85f, 1.15f), Scale));

		Species.Component->AddInstance(Transform, /*bWorldSpace*/ true);
		++Planted;

		if (bAddTrunk && TrunkComponent != nullptr)
		{
			// A slim trunk under the canopy, so the tree reads as a tree rather than a blob.
			const float TrunkScale = Scale * 1.6f;
			FTransform TrunkTransform;
			TrunkTransform.SetLocation(Base + FVector(0.0f, 0.0f, 50.0f * TrunkScale));
			TrunkTransform.SetRotation(FQuat(FRotator(0.0f, Yaw, 0.0f)));
			TrunkTransform.SetScale3D(FVector(0.18f * Scale, 0.18f * Scale, TrunkScale));
			TrunkComponent->AddInstance(TrunkTransform, /*bWorldSpace*/ true);
		}
	}

	UE_LOG(LogVRX, Log, TEXT("Vegetation: planted %d instances"), Planted);
}

void AVRXVegetation::Scatter()
{
	FRandomStream Random(RandomSeed);

	TArray<FVector> ConiferPoints;
	TArray<FVector> BroadleafPoints;
	TArray<FVector> ScrubPoints;
	TArray<FVector> RockPoints;

	int32 Tested = 0;
	int32 Traced = 0;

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

		const float Roll = Random.FRand();

		// Trees need a little elevation and gentle ground; scrub and rock may creep
		// closer to the water. Without this the shoreline grows trunks in the shallows.
		const bool bInland = Location.Z > WaterLevelZ + 250.0f;

		if (bInland && Slope < 12.0f && Roll < 0.42f)
		{
			ConiferPoints.Add(Location);
		}
		else if (bInland && Slope < 18.0f && Roll < 0.78f)
		{
			BroadleafPoints.Add(Location);
		}
		else if (Slope < 28.0f && Roll < 0.94f)
		{
			ScrubPoints.Add(Location);
		}
		else
		{
			RockPoints.Add(Location);
		}
	}

	// Shuffle so each species gets an even spread over the whole area instead of
	// clustering wherever the scatter loop happened to produce candidates.
	auto Shuffle = [&Random](TArray<FVector>& Points)
	{
		for (int32 i = Points.Num() - 1; i > 0; --i)
		{
			Points.Swap(i, Random.RandRange(0, i));
		}
	};
	Shuffle(ConiferPoints);
	Shuffle(BroadleafPoints);
	Shuffle(ScrubPoints);
	Shuffle(RockPoints);

	FVRXVegetationSpecies Conifers;
	Conifers.Component = ConiferComponent;
	Conifers.Count = FMath::Min(ConiferPoints.Num(), 520);
	Conifers.MinScale = 4.0f;
	Conifers.MaxScale = 13.0f;

	FVRXVegetationSpecies Broadleaf;
	Broadleaf.Component = BroadleafComponent;
	Broadleaf.Count = FMath::Min(BroadleafPoints.Num(), 640);
	Broadleaf.MinScale = 3.0f;
	Broadleaf.MaxScale = 9.0f;

	FVRXVegetationSpecies Scrub;
	Scrub.Component = ScrubComponent;
	Scrub.Count = FMath::Min(ScrubPoints.Num(), 950);
	Scrub.MinScale = 0.7f;
	Scrub.MaxScale = 2.2f;

	FVRXVegetationSpecies Rocks;
	Rocks.Component = RockComponent;
	Rocks.Count = FMath::Min(RockPoints.Num(), 180);
	Rocks.MinScale = 0.6f;
	Rocks.MaxScale = 2.6f;

	PlantSpecies(Conifers, ConiferPoints, Random, /*bAddTrunk*/ false);
	PlantSpecies(Broadleaf, BroadleafPoints, Random, /*bAddTrunk*/ true);
	PlantSpecies(Scrub, ScrubPoints, Random, /*bAddTrunk*/ false);
	PlantSpecies(Rocks, RockPoints, Random, /*bAddTrunk*/ false);

	UE_LOG(LogVRX, Log,
		TEXT("Vegetation: %d candidates, %d hit the terrain, %d conifer / %d broadleaf / %d scrub / %d rock"),
		Tested, Traced, ConiferPoints.Num(), BroadleafPoints.Num(), ScrubPoints.Num(), RockPoints.Num());
}

void AVRXVegetation::BeginPlay()
{
	Super::BeginPlay();

	// Scatter on BeginPlay rather than in the constructor: line traces need a world.
	if (ConiferComponent && ConiferComponent->GetInstanceCount() == 0)
	{
		Scatter();
	}
}
