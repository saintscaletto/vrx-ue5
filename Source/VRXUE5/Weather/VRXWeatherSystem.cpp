// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Weather/VRXWeatherSystem.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "VRXUE5.h"


namespace
{
	/** Default cloud material in the engine; its coverage parameters are what we drive. */
	/** Tag identifying the ambient fill light this system owns. */
	const FName FillLightTag(TEXT("VRX_FillLight"));

	const TCHAR* CloudMaterialPath = TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud.m_SimpleVolumetricCloud");

	/**
	 * Sunlight falls off as it gets low: a low sun shines through more atmosphere.
	 * Returns a 0..1 multiplier on the preset's nominal intensity.
	 */
	float ElevationFalloff(float ElevationDeg)
	{
		if (ElevationDeg <= 0.0f)
		{
			return 0.0f;
		}

		const float Sine = FMath::Sin(FMath::DegreesToRadians(FMath::Min(ElevationDeg, 90.0f)));
		// sqrt keeps the low sun usable rather than ramping straight to nothing.
		return FMath::Clamp(FMath::Sqrt(Sine), 0.0f, 1.0f);
	}

	/**
	 * Colour temperature that warms towards the horizon.
	 *
	 * Not taken down to true sunset kelvin: at 1900 K the image turns blood red, which is
	 * accurate for a light source but not for what a camera does with it once the sky and
	 * fog are also lit.
	 */
	float SunsetTemperature(float ElevationDeg)
	{
		const float Factor = FMath::Clamp(ElevationDeg / 30.0f, 0.0f, 1.0f);
		return FMath::Lerp(2600.0f, 5600.0f, Factor);
	}

	bool ReadFloat(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, float& InOut)
	{
		double Value = 0.0;
		if (Object->TryGetNumberField(Field, Value))
		{
			InOut = static_cast<float>(Value);
			return true;
		}
		return false;
	}

	/**
	 * Parse one preset object.
	 *
	 * Fields are optional: anything absent keeps the struct default, so a preset only has
	 * to state what differs from a fair day.
	 */
	FVRXWeatherPreset ParsePreset(const TSharedPtr<FJsonObject>& Object)
	{
		FVRXWeatherPreset Preset;

		FString Name;
		if (Object->TryGetStringField(TEXT("name"), Name))
		{
			Preset.Name = Name;
		}

		ReadFloat(Object, TEXT("sun_elevation_deg"), Preset.SunElevationDeg);
		ReadFloat(Object, TEXT("sun_azimuth_deg"), Preset.SunAzimuthDeg);
		ReadFloat(Object, TEXT("sun_intensity"), Preset.SunIntensity);
		ReadFloat(Object, TEXT("sun_temperature_k"), Preset.SunTemperatureK);
		ReadFloat(Object, TEXT("skylight_intensity"), Preset.SkyLightIntensity);
		ReadFloat(Object, TEXT("fill_light_intensity"), Preset.FillLightIntensity);
		ReadFloat(Object, TEXT("cloud_coverage"), Preset.CloudCoverage);

		const TArray<TSharedPtr<FJsonValue>>* Albedo = nullptr;
		if (Object->TryGetArrayField(TEXT("cloud_albedo"), Albedo) && Albedo != nullptr && Albedo->Num() >= 3)
		{
			Preset.CloudAlbedo = FLinearColor(
				static_cast<float>((*Albedo)[0]->AsNumber()),
				static_cast<float>((*Albedo)[1]->AsNumber()),
				static_cast<float>((*Albedo)[2]->AsNumber()), 1.0f);
		}
		ReadFloat(Object, TEXT("storminess"), Preset.Storminess);
		ReadFloat(Object, TEXT("fog_density"), Preset.FogDensity);
		ReadFloat(Object, TEXT("fog_height_falloff"), Preset.FogHeightFalloff);
		ReadFloat(Object, TEXT("wind_speed_ms"), Preset.WindSpeedMs);
		ReadFloat(Object, TEXT("wind_direction_deg"), Preset.WindDirectionDeg);
		ReadFloat(Object, TEXT("significant_wave_height_cm"), Preset.SignificantWaveHeightCm);
		ReadFloat(Object, TEXT("peak_period_s"), Preset.PeakPeriodS);

		FString Precipitation;
		if (Object->TryGetStringField(TEXT("precipitation"), Precipitation) && !Precipitation.IsEmpty()
			&& !Precipitation.Equals(TEXT("none"), ESearchCase::IgnoreCase))
		{
			UE_LOG(LogVRX, Warning,
				TEXT("Preset '%s' requests precipitation '%s', which is not implemented: no Niagara assets exist yet"),
				*Preset.Name, *Precipitation);
		}

		return Preset;
	}
}

AVRXWeatherSystem::AVRXWeatherSystem()
{
	PrimaryActorTick.bCanEverTick = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AVRXWeatherSystem::CacheSceneActors()
{
	if (bActorsCached)
	{
		return;
	}

	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = *It;
		break;
	}

	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		SkyLight = *It;
		break;
	}

	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		Fog = *It;
		break;
	}

	for (TActorIterator<AVolumetricCloud> It(GetWorld()); It; ++It)
	{
		Cloud = *It;
		break;
	}

	// The fill light is created on demand rather than authored in the level, so the level
	// stays a plain geometry scene and the weather owns all of the lighting.
	// Found by tag rather than by label: labels are editor-only data and are not
	// populated in a packaged build.
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(FillLightTag))
		{
			FillLight = *It;
			break;
		}
	}

	if (FillLight == nullptr)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// Straight down: a uniform dome rather than a directional key.
		FillLight = GetWorld()->SpawnActor<ADirectionalLight>(
			ADirectionalLight::StaticClass(), FVector::ZeroVector, FRotator(-90.0f, 0.0f, 0.0f), Params);

		if (FillLight != nullptr)
		{
			FillLight->SetActorLabel(TEXT("VRX_FillLight"));
			FillLight->Tags.Add(FillLightTag);
			if (UDirectionalLightComponent* FillComponent = Cast<UDirectionalLightComponent>(
				FillLight->GetLightComponent()))
			{
				FillComponent->SetMobility(EComponentMobility::Movable);
				FillComponent->CastShadows = false;
				FillComponent->bCastVolumetricShadow = false;
				FillComponent->SetAtmosphereSunLight(false);
				FillComponent->SetIntensity(0.0f);
				FillComponent->MarkRenderStateDirty();
			}
		}
	}

	if (Cloud != nullptr)
	{
		if (UVolumetricCloudComponent* CloudComponent = Cloud->FindComponentByClass<UVolumetricCloudComponent>())
		{
			if (UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(nullptr, CloudMaterialPath))
			{
				CloudMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, CloudComponent);
				if (CloudMaterial != nullptr)
				{
					CloudComponent->SetMaterial(CloudMaterial);
				}
			}
		}
	}

	UE_LOG(LogVRX, Log, TEXT("Weather: found sun=%s fill=%s skylight=%s fog=%s cloud=%s cloudMID=%s"),
		Sun ? TEXT("yes") : TEXT("no"),
		FillLight ? TEXT("yes") : TEXT("no"),
		Sun ? TEXT("yes") : TEXT("no"),
		SkyLight ? TEXT("yes") : TEXT("no"),
		Fog ? TEXT("yes") : TEXT("no"),
		Cloud ? TEXT("yes") : TEXT("no"),
		CloudMaterial ? TEXT("yes") : TEXT("no"));

	bActorsCached = true;
}

bool AVRXWeatherSystem::LoadPresets(const FString& JsonPath)
{
	const FString FullPath = FPaths::IsRelative(JsonPath)
		? FPaths::Combine(FPaths::ProjectDir(), JsonPath)
		: JsonPath;

	FString Raw;
	if (!FFileHelper::LoadFileToString(Raw, *FullPath))
	{
		UE_LOG(LogVRX, Warning, TEXT("Weather: cannot read %s"), *FullPath);
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Raw);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogVRX, Error, TEXT("Weather: %s is not valid JSON"), *FullPath);
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* PresetArray = nullptr;
	if (!Root->TryGetArrayField(TEXT("presets"), PresetArray) || PresetArray == nullptr)
	{
		UE_LOG(LogVRX, Error, TEXT("Weather: %s has no 'presets' array"), *FullPath);
		return false;
	}

	Presets.Presets.Reset();
	for (const TSharedPtr<FJsonValue>& Value : *PresetArray)
	{
		const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
		if (!Object.IsValid())
		{
			continue;
		}
		Presets.Presets.Add(ParsePreset(Object));
	}

	UE_LOG(LogVRX, Log, TEXT("Weather: loaded %d presets from %s"), Presets.Presets.Num(), *FullPath);
	return Presets.Presets.Num() > 0;
}

TArray<FString> AVRXWeatherSystem::GetPresetNames() const
{
	TArray<FString> Names;
	Names.Reserve(Presets.Presets.Num());
	for (const FVRXWeatherPreset& Preset : Presets.Presets)
	{
		Names.Add(Preset.Name);
	}
	return Names;
}

bool AVRXWeatherSystem::ApplyPreset(const FString& PresetName)
{
	const FVRXWeatherPreset* Preset = Presets.Find(PresetName);
	if (Preset == nullptr)
	{
		UE_LOG(LogVRX, Warning, TEXT("Weather: no preset named '%s' (have: %s)"),
			*PresetName, *FString::Join(GetPresetNames(), TEXT(", ")));
		return false;
	}

	ApplyPresetStruct(*Preset);
	return true;
}

void AVRXWeatherSystem::ApplyPresetStruct(const FVRXWeatherPreset& Preset)
{
	CacheSceneActors();
	ActivePreset = Preset;

	// --- sun -------------------------------------------------------------------
	if (Sun != nullptr)
	{
		if (UDirectionalLightComponent* LightComponent = Cast<UDirectionalLightComponent>(
			Sun->GetLightComponent()))
		{
			// A directional light points along its -X axis: pitch -90 looks straight down,
			// so elevation maps directly onto negative pitch.
			Sun->SetActorRotation(FRotator(-Preset.SunElevationDeg, Preset.SunAzimuthDeg, 0.0f));

			const float Falloff = ElevationFalloff(Preset.SunElevationDeg);
			LightComponent->SetIntensity(Preset.SunIntensity * Falloff);
			LightComponent->SetUseTemperature(true);
			LightComponent->SetTemperature(SunsetTemperature(Preset.SunElevationDeg));

			// Below the horizon there is no sun; the sky light carries the scene.
			LightComponent->SetVisibility(Preset.SunElevationDeg > -1.0f);
			LightComponent->MarkRenderStateDirty();

			UE_LOG(LogVRX, Log, TEXT("Weather '%s': sun elevation %.1f, intensity %.2f"),
				*Preset.Name, Preset.SunElevationDeg, Preset.SunIntensity * Falloff);
		}
	}

	// --- sky -------------------------------------------------------------------
	if (SkyLight != nullptr)
	{
		if (USkyLightComponent* SkyComponent = SkyLight->FindComponentByClass<USkyLightComponent>())
		{
			// The sky dims with the sun but keeps a generous floor. Exposure in this project
			// is fixed, so an aggressive night falloff would render a black frame instead of
			// a dark one; the moon and stars are not modelled, so ambient light has to carry
			// a night scene on its own.
			const float NightFactor = FMath::Clamp((Preset.SunElevationDeg + 15.0f) / 25.0f, 0.35f, 1.0f);
			SkyComponent->SetIntensity(Preset.SkyLightIntensity * NightFactor);

			// A sky light built in a -nullrhi commandlet never captured the sky, so its
			// cubemap is black and multiplying it by any intensity still gives black.
			// Recapture now that a render device exists and the sun has been moved.
			SkyComponent->RecaptureSky();
			SkyComponent->MarkRenderStateDirty();
		}
	}

	// --- ambient fill ----------------------------------------------------------
	if (FillLight != nullptr)
	{
		if (UDirectionalLightComponent* FillComponent = Cast<UDirectionalLightComponent>(
			FillLight->GetLightComponent()))
		{
			FillComponent->SetIntensity(Preset.FillLightIntensity);
			// Cool and flat: this is skylight through cloud, not a second sun.
			FillComponent->SetUseTemperature(true);
			FillComponent->SetTemperature(7200.0f);
			FillComponent->SetVisibility(Preset.FillLightIntensity > 0.0f);
			FillComponent->MarkRenderStateDirty();
		}
	}

	// --- fog -------------------------------------------------------------------
	if (Fog != nullptr)
	{
		if (UExponentialHeightFogComponent* FogComponent = Fog->FindComponentByClass<UExponentialHeightFogComponent>())
		{
			FogComponent->SetFogDensity(Preset.FogDensity);
			FogComponent->SetFogHeightFalloff(FMath::Max(Preset.FogHeightFalloff, 0.001f));
			FogComponent->MarkRenderStateDirty();
		}
	}

	// --- clouds ----------------------------------------------------------------
	if (CloudMaterial != nullptr)
	{
		// These two are the documented coverage controls of m_SimpleVolumetricCloud.
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), Preset.CloudCoverage);
		CloudMaterial->SetScalarParameterValue(TEXT("StormClouds"), Preset.Storminess);
		CloudMaterial->SetVectorParameterValue(TEXT("Cloud_AlbedoColor"), Preset.CloudAlbedo);
	}
	else
	{
		UE_LOG(LogVRX, Warning, TEXT("Weather: no cloud material instance; coverage not applied"));
	}

	UE_LOG(LogVRX, Log,
		TEXT("Weather '%s' applied: clouds %.2f, storm %.2f, fog %.4f, wind %.1f m/s @ %.0f deg"),
		*Preset.Name, Preset.CloudCoverage, Preset.Storminess, Preset.FogDensity,
		Preset.WindSpeedMs, Preset.WindDirectionDeg);
}

FVector AVRXWeatherSystem::GetWindVelocity() const
{
	// Wind is expressed as the direction it blows towards, in the horizontal plane.
	const float Radians = FMath::DegreesToRadians(ActivePreset.WindDirectionDeg);
	// Unreal works in centimetres, so m/s becomes cm/s.
	const float SpeedCm = ActivePreset.WindSpeedMs * 100.0f;
	return FVector(FMath::Cos(Radians) * SpeedCm, FMath::Sin(Radians) * SpeedCm, 0.0f);
}

void AVRXWeatherSystem::BeginPlay()
{
	Super::BeginPlay();

	LoadPresets(PresetFile);

	// The command line wins over the level default, so a preset can be chosen per run:
	//   -VRXWeather=storm
	FString Requested = DefaultPreset;
	FParse::Value(FCommandLine::Get(), TEXT("VRXWeather="), Requested);

	if (!ApplyPreset(Requested))
	{
		UE_LOG(LogVRX, Warning, TEXT("Weather: falling back to the first preset"));
		if (Presets.Presets.Num() > 0)
		{
			ApplyPresetStruct(Presets.Presets[0]);
		}
	}
}
