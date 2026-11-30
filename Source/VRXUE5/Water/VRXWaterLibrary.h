// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VRXWaterLibrary.generated.h"

class AWaterZone;
class UWaterWavesBase;
class UWaterBodyComponent;

UCLASS()
class VRXUE5_API UVRXWaterLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Rebuild the wave set of a water body from its generator.
	 *
	 * UGerstnerWaterWaves only recomputes in its constructor, so assigning a new generator
	 * afterwards (which is what content generation does) leaves the previous wave list and
	 * the GPU wave buffer in place -- the surface keeps rendering flat. RecomputeWaves is
	 * protected from scripting, which is why this wrapper exists.
	 */
	UFUNCTION(BlueprintCallable, Category = "VRX|Water")
	static void RebuildWaves(UWaterBodyComponent* WaterBodyComponent);

	/** Number of waves currently generated, for verification. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Water")
	static int32 GetWaveCount(UWaterBodyComponent* WaterBodyComponent);

	/** Maximum wave height the current wave set can reach, in centimetres. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Water")
	static float GetMaxWaveHeight(UWaterBodyComponent* WaterBodyComponent);

	/**
	 * Enable local-only tessellation on a water zone.
	 *
	 * The setting is not exposed to scripting, but it matters for a zone the size of a
	 * venue: in local mode the water mesh and its info texture are generated for a sliding
	 * window around the view, instead of sampling the entire zone at one fixed resolution.
	 * Set through reflection so the private property can be reached.
	 */
	UFUNCTION(BlueprintCallable, Category = "VRX|Water")
	static bool SetLocalTessellation(AWaterZone* WaterZone, bool bEnabled, float ExtentCm);

	/**
	 * Make a water body's geometry agree with the zone it lives in.
	 *
	 * AWaterBodyOcean serialises a mesh built from OceanExtents, and the plugin itself
	 * warns when that mesh no longer matches the WaterZone ("has a serialized mesh which
	 * does not match the WaterZone it belongs to"). Content generated headless never
	 * rebuilds it, so the ocean keeps the 200 m mesh it was spawned with while the zone is
	 * kilometres wide -- which is exactly the symptom of water appearing only at distance.
	 * This sets both extents and forces the render data to rebuild with a live renderer.
	 */
	UFUNCTION(BlueprintCallable, Category = "VRX|Water")
	static bool ConfigureOcean(AWaterBody* WaterBody, float ExtentCm);

	/** Diagnostic: log the water body's mesh bounds so extent mismatches are visible. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Water")
	static void LogWaterMesh(AWaterBody* WaterBody);
};
