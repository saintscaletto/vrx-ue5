// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "GerstnerWaterWaves.h"
#include "VRXOceanWaveGenerator.generated.h"

/**
 * Spectral ocean wave generator for the VRX-UE5 water surface.
 *
 * The stock UE5 "GerstnerWaterWaveGeneratorSpectrum" is an unimplemented stub in 5.5
 * (GenerateGerstnerWaves_Implementation is empty), so VRX-UE5 ships its own.
 *
 * Waves are sampled from a JONSWAP (default) or Pierson-Moskowitz spectrum, which is
 * the standard model for wind-driven sea states. Sea state is described the way
 * oceanographers and marine engineers describe it: significant wave height Hs and
 * peak period Tp. Component amplitudes are normalised so that the generated surface
 * satisfies Hs = 4*sqrt(m0).
 *
 * Units are Unreal centimetres: SignificantWaveHeight is in cm (100 cm = 1 m).
 * All parameters are intended to be driven from the project JSON config.
 */
UCLASS(EditInlineNew, BlueprintType, NotBlueprintable, meta = (DisplayName = "VRX Ocean Spectrum"))
class VRXUE5_API UVRXOceanWaveGenerator : public UGerstnerWaterWaveGeneratorBase
{
	GENERATED_BODY()

public:
	UVRXOceanWaveGenerator();

	virtual void GenerateGerstnerWaves_Implementation(TArray<FGerstnerWave>& OutWaves) const override;

	/** Significant wave height Hs (cm). Hs is the mean of the highest third of the waves. 100 cm = calm sea, 300 cm = rough. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea State", meta = (UIMin = 1.0, ClampMin = 1.0, UIMax = 1000.0))
	float SignificantWaveHeight = 100.0f;

	/** Peak period Tp in seconds. Longer period = longer, more powerful swell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea State", meta = (UIMin = 1.0, ClampMin = 1.0, UIMax = 30.0))
	float PeakPeriod = 5.0f;

	/** Direction the waves travel towards, in degrees (0 = +X, 90 = +Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea State", meta = (UIMin = 0.0, ClampMax = 360.0))
	float WindDirectionDeg = 0.0f;

	/** Half-angle of directional spreading, in degrees. 0 = unidirectional swell, 60+ = fully developed wind sea. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea State", meta = (UIMin = 0.0, ClampMin = 0.0, ClampMax = 180.0))
	float DirectionalSpreadDeg = 30.0f;

	/** Number of summed wave components. More = richer surface, higher GPU cost. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum", meta = (UIMin = 1, ClampMin = 1, ClampMax = 128))
	int32 NumWaves = 32;

	/** Spectral model. JONSWAP models a fetch-limited (coastal) sea, which is what Sydney Regatta is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum")
	bool bUseJONSWAP = true;

	/** JONSWAP peak enhancement factor. 1.0 = Pierson-Moskowitz, 3.3 = standard JONSWAP. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum", meta = (UIMin = 1.0, ClampMin = 1.0, ClampMax = 10.0, EditCondition = "bUseJONSWAP"))
	float Gamma = 3.3f;

	/** Chop / steepness of the wave crests, 0..1. Higher values give sharper, more dramatic crests. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum", meta = (UIMin = 0.0, ClampMin = 0.0, ClampMax = 1.0))
	float Chop = 0.9f;

	/** Frequency band as a multiple of the peak frequency. Low cut = longest swell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum", meta = (UIMin = 0.1, ClampMin = 0.1, ClampMax = 1.0))
	float MinFrequencyRatio = 0.6f;

	/** Frequency band as a multiple of the peak frequency. High cut = shortest chop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum", meta = (UIMin = 1.0, ClampMin = 1.0, ClampMax = 10.0))
	float MaxFrequencyRatio = 3.0f;

	/**
	 * Visual amplification applied after the physical normalisation.
	 *
	 * A spectrally correct Hs = 3 m sea has components of a few tens of centimetres, which
	 * is accurate and nearly invisible from a camera tens of metres above the water. This
	 * factor scales the component amplitudes so the surface reads at venue scale, the same
	 * way the stock UE generator ships waves far larger than any real sea. Keep it at 1 for
	 * physically faithful forcing; the values used for a sensor image are the real ones.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum", meta = (UIMin = 1.0, ClampMin = 1.0, ClampMax = 20.0))
	float AmplitudeBoost = 4.0f;

	/** Random seed, so a given sea state is reproducible between runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectrum")
	int32 Seed = 1337;

private:
	/** JONSWAP spectrum value for frequency f (Hz), unnormalised. */
	float JONSWAP(float Frequency, float PeakFrequency, float GammaValue) const;

	/** Pierson-Moskowitz spectrum value for frequency f (Hz), unnormalised. */
	float PiersonMoskowitz(float Frequency, float PeakFrequency) const;
};
