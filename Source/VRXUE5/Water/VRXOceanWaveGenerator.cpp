// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Water/VRXOceanWaveGenerator.h"

namespace
{
	/** Gravity in Unreal centimetres per second squared. */
	constexpr float GravityCm = 980.0f;

	/**
	 * Deep-water wavelength from angular frequency: omega^2 = k*g  =>  lambda = g / (2*pi*f^2).
	 * Matches the dispersion relation used by FGerstnerWave::Recompute().
	 */
	float WavelengthFromFrequency(float Frequency)
	{
		return GravityCm / (2.0f * PI * Frequency * Frequency);
	}
}

UVRXOceanWaveGenerator::UVRXOceanWaveGenerator()
{
	// Defaults describe a moderate coastal sea: Hs = 1 m, Tp = 5 s.
}

float UVRXOceanWaveGenerator::JONSWAP(float Frequency, float PeakFrequency, float GammaValue) const
{
	if (Frequency <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	// Peak shape parameter: 3.3 in the standard formulation when a spectrum is not supplied.
	const float Sigma = (Frequency <= PeakFrequency) ? 0.07f : 0.09f;
	const float Ratio = Frequency / PeakFrequency;

	// alpha is folded in as a constant here; amplitudes are renormalised to Hs afterwards,
	// so only the spectral *shape* matters for the relative distribution of energy.
	const float Exponent = FMath::Exp(-(FMath::Square(Frequency - PeakFrequency)) / (2.0f * Sigma * Sigma * PeakFrequency * PeakFrequency));
	const float PeakEnhancement = FMath::Pow(GammaValue, Exponent);

	// S(f) ~ f^-5 * exp(-5/4 * (fp/f)^4) * gamma^r
	const float Tail = FMath::Pow(Frequency, -5.0f);
	const float Steep = FMath::Exp(-1.25f * FMath::Pow(Ratio, -4.0f));

	return Tail * Steep * PeakEnhancement;
}

float UVRXOceanWaveGenerator::PiersonMoskowitz(float Frequency, float PeakFrequency) const
{
	if (Frequency <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	const float Ratio = Frequency / PeakFrequency;
	const float Tail = FMath::Pow(Frequency, -5.0f);
	const float Steep = FMath::Exp(-1.25f * FMath::Pow(Ratio, -4.0f));
	return Tail * Steep;
}

void UVRXOceanWaveGenerator::GenerateGerstnerWaves_Implementation(TArray<FGerstnerWave>& OutWaves) const
{
	check(OutWaves.Num() == 0);

	const int32 WaveCount = FMath::Clamp(NumWaves, 1, 128);
	const float PeakFrequency = 1.0f / FMath::Max(PeakPeriod, KINDA_SMALL_NUMBER);
	const float WaveHeight = FMath::Max(SignificantWaveHeight, 1.0f) * 0.01f; // cm -> m for spectrum maths

	const float MinFrequency = PeakFrequency * FMath::Clamp(MinFrequencyRatio, 0.1f, 1.0f);
	const float MaxFrequency = PeakFrequency * FMath::Max(MaxFrequencyRatio, 1.05f);

	FRandomStream Random(Seed);

	// --- 1. Sample the spectrum -------------------------------------------------
	// Frequencies are distributed geometrically so the long swell gets as many
	// components as the short chop. Bands are log-spaced, so each component gets its
	// own df and therefore its own share of spectral energy.
	TArray<float> Frequencies;
	TArray<float> Amplitudes;
	Frequencies.Reserve(WaveCount + 1);
	Amplitudes.Reserve(WaveCount + 1);

	const float LogMin = FMath::Loge(MinFrequency);
	const float LogMax = FMath::Loge(MaxFrequency);
	const float LogStep = (LogMax - LogMin) / static_cast<float>(WaveCount);

	float EnergySum = 0.0f;

	for (int32 Index = 0; Index < WaveCount; ++Index)
	{
		const float Frequency = FMath::Exp(LogMin + LogStep * (static_cast<float>(Index) + 0.5f));
		// Band width of this component, in Hz. Integral of S(f) df over the band ~ S(f)*df.
		const float BandWidth = FMath::Exp(LogMin + LogStep * (static_cast<float>(Index) + 1.0f))
			- FMath::Exp(LogMin + LogStep * static_cast<float>(Index));

		const float SpectrumValue = bUseJONSWAP
			? JONSWAP(Frequency, PeakFrequency, Gamma)
			: PiersonMoskowitz(Frequency, PeakFrequency);

		const float ComponentAmplitude = FMath::Sqrt(FMath::Max(2.0f * SpectrumValue * BandWidth, 0.0f));

		if (ComponentAmplitude <= 0.0f)
		{
			continue;
		}

		Frequencies.Add(Frequency);
		Amplitudes.Add(ComponentAmplitude);
		EnergySum += FMath::Square(ComponentAmplitude);
	}

	if (Frequencies.Num() == 0 || EnergySum <= SMALL_NUMBER)
	{
		return;
	}

	// --- 2. Normalise so that Hs = 4 * sqrt(m0) --------------------------------
	// m0 = sum(a_i^2 / 2) for a sum of sinusoids, and Hs = 4*sqrt(m0).
	const float CurrentHs = 4.0f * FMath::Sqrt(EnergySum * 0.5f);
	const float Normalisation = WaveHeight / FMath::Max(CurrentHs, KINDA_SMALL_NUMBER);

	// --- 3. Emit Gerstner components -------------------------------------------
	const float BaseDirectionRad = FMath::DegreesToRadians(WindDirectionDeg);
	const float SpreadRad = FMath::DegreesToRadians(FMath::Clamp(DirectionalSpreadDeg, 0.0f, 180.0f));

	OutWaves.Reserve(Frequencies.Num());

	for (int32 Index = 0; Index < Frequencies.Num(); ++Index)
	{
		const float Frequency = Frequencies[Index];

		// Directional spreading: cos^2s distribution approximated by a random draw inside
		// the spread cone, biased towards the principal wind direction.
		float SpreadSample = 0.0f;
		if (SpreadRad > KINDA_SMALL_NUMBER)
		{
			const float U1 = FMath::Max(Random.FRand(), 0.0001f);
			const float U2 = Random.FRand();
			// Sum of two uniform draws is triangular, which concentrates energy around 0.
			SpreadSample = (U1 + U2) * 0.5f;
			SpreadSample = SpreadSample * 2.0f - 1.0f;
		}
		const float DirectionRad = BaseDirectionRad + SpreadSample * SpreadRad;

		const float AmplitudeM = Amplitudes[Index] * Normalisation * AmplitudeBoost;
		const float WavelengthM = WavelengthFromFrequency(Frequency);

		FGerstnerWave& Wave = OutWaves.AddDefaulted_GetRef();
		Wave.Direction = FVector(FMath::Cos(DirectionRad), FMath::Sin(DirectionRad), 0.0f);

		// Unreal works in centimetres.
		Wave.WaveLength = FMath::Max(WavelengthM * 100.0f, 1.0f);
		Wave.Amplitude = FMath::Max(AmplitudeM * 100.0f, 0.01f);

		// Steepness is the Gerstner "chop" factor. Keep the short waves from folding over
		// by limiting Q*k*A, which for this parameterisation equals Steepness.
		Wave.Steepness = FMath::Clamp(Chop, 0.0f, 1.0f);
	}
}
