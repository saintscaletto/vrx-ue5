// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VRXWaterLibrary.generated.h"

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
};
