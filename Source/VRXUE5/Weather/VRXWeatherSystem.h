// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weather/VRXWeatherTypes.h"
#include "VRXWeatherSystem.generated.h"

class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class AVolumetricCloud;
class UMaterialInstanceDynamic;

/**
 * Drives the atmosphere from named weather presets.
 *
 * Presets live in a JSON file (Config/WeatherPresets.json by default) so the weather
 * changes without recompiling, which is what masterprompt.md section 4.4 asks for. The
 * actor finds the scene's sun, sky light, fog and cloud actors and applies a preset to
 * them, including the sun's position for a given elevation and azimuth, so the lighting
 * follows the time of day instead of being baked into the level.
 *
 * Not implemented: precipitation. Rain and snow need Niagara systems with authored
 * assets, which this project does not have yet; the configuration reads a
 * `precipitation` field and logs that it is unsupported rather than pretending.
 */
UCLASS()
class VRXUE5_API AVRXWeatherSystem : public AActor
{
	GENERATED_BODY()

public:
	AVRXWeatherSystem();

	virtual void BeginPlay() override;

	/** Load presets from a JSON file. Returns false and logs if the file cannot be parsed. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Weather")
	bool LoadPresets(const FString& JsonPath);

	/** Apply a named preset. Returns false if the name is unknown. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Weather")
	bool ApplyPreset(const FString& PresetName);

	/** Apply an explicit preset, e.g. built in code or Blueprint. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Weather")
	void ApplyPresetStruct(const FVRXWeatherPreset& Preset);

	/** Names of every loaded preset. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Weather")
	TArray<FString> GetPresetNames() const;

	/** Preset applied at BeginPlay; can also be set with -VRXWeather=<name> on the command line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Weather")
	FString DefaultPreset = TEXT("fair");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Weather")
	FString PresetFile = TEXT("Config/WeatherPresets.json");

	/** Currently applied preset, readable from other systems (the vessel will read the wind). */
	UPROPERTY(BlueprintReadOnly, Category = "VRX|Weather")
	FVRXWeatherPreset ActivePreset;

	/** Wind in m/s from the active preset. */
	UFUNCTION(BlueprintPure, Category = "VRX|Weather")
	FVector GetWindVelocity() const;

private:
	void CacheSceneActors();

	UPROPERTY(Transient)
	TObjectPtr<ADirectionalLight> Sun;

	/** Shadowless downward light standing in for the diffuse cloud-base dome. */
	UPROPERTY(Transient)
	TObjectPtr<ADirectionalLight> FillLight;

	UPROPERTY(Transient)
	TObjectPtr<ASkyLight> SkyLight;

	UPROPERTY(Transient)
	TObjectPtr<AExponentialHeightFog> Fog;

	UPROPERTY(Transient)
	TObjectPtr<AVolumetricCloud> Cloud;

	/** Dynamic instance of the cloud material, whose coverage parameters are driven here. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;

	UPROPERTY(Transient)
	FVRXWeatherPresetSet Presets;

	bool bActorsCached = false;
};
