// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "VRXWeatherTypes.generated.h"

/**
 * One weather state.
 *
 * Every field here is driven from JSON so the weather can be changed without
 * recompiling, which is the requirement in masterprompt.md section 4.4. The defaults
 * describe a fair-weather afternoon, matching the reference renders.
 */
USTRUCT(BlueprintType)
struct FVRXWeatherPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	FString Name = TEXT("fair");

	/** Sun elevation above the horizon, in degrees. Negative means the sun is down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = -90.0, ClampMax = 90.0))
	float SunElevationDeg = 38.0f;

	/** Compass direction the sun light comes from, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = 0.0, ClampMax = 360.0))
	float SunAzimuthDeg = 120.0f;

	/** Directional light intensity in lux at full elevation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = 0.0))
	float SunIntensity = 10.0f;

	/** Colour temperature of the sun, in kelvin. 5600 is daylight, 2000 is sunset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = 1000.0, ClampMax = 20000.0))
	float SunTemperatureK = 5600.0f;

	/** Sky light intensity multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky", meta = (ClampMin = 0.0))
	float SkyLightIntensity = 1.0f;

	/**
	 * Ambient fill intensity.
	 *
	 * Under a solid overcast the sun is occluded and the captured sky cube is dark, so a
	 * sky light alone cannot light the scene: real overcast illumination comes from the
	 * bright cloud base overhead. This drives a second, shadowless downward light that
	 * stands in for that diffuse dome. 0 for clear weather.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky", meta = (ClampMin = 0.0))
	float FillLightIntensity = 0.0f;

	/** Volumetric cloud coverage, 0 = clear, 1 = overcast. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = 0.0, ClampMax = 1.0))
	float CloudCoverage = 0.35f;

	/**
	 * Cloud albedo colour.
	 *
	 * The engine's simple volumetric cloud material renders a dark deck from below once
	 * coverage gets high, because it is lit from above by the sun. Real overcast is
	 * bright: the cloud base scatters the light. Raising this makes a thick layer read as
	 * a luminous grey ceiling instead of a black one.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds")
	FLinearColor CloudAlbedo = FLinearColor(0.85f, 0.87f, 0.9f, 1.0f);

	/** Storm cloud weighting, 0 = fair weather cumulus, 1 = dark storm cells. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = 0.0, ClampMax = 1.0))
	float Storminess = 0.0f;

	/** Exponential height fog density. 0.004 is a clear coastal day, 0.05 is thick haze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = 0.0))
	float FogDensity = 0.004f;

	/** Height falloff of the fog: smaller values spread the fog higher. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = 0.001))
	float FogHeightFalloff = 0.15f;

	/** Horizontal wind speed in metres per second. Not visualised yet; the vessel will use it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind", meta = (ClampMin = 0.0))
	float WindSpeedMs = 6.0f;

	/** Direction the wind blows towards, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind", meta = (ClampMin = 0.0, ClampMax = 360.0))
	float WindDirectionDeg = 35.0f;

	/** Sea state paired with this weather, as significant wave height in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea", meta = (ClampMin = 0.0))
	float SignificantWaveHeightCm = 90.0f;

	/** Sea state peak period, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea", meta = (ClampMin = 1.0))
	float PeakPeriodS = 5.0f;
};

/** A named collection of presets, as read from the JSON config. */
USTRUCT(BlueprintType)
struct FVRXWeatherPresetSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather")
	TArray<FVRXWeatherPreset> Presets;

	const FVRXWeatherPreset* Find(const FString& PresetName) const
	{
		return Presets.FindByPredicate([&PresetName](const FVRXWeatherPreset& Preset)
		{
			return Preset.Name.Equals(PresetName, ESearchCase::IgnoreCase);
		});
	}
};
