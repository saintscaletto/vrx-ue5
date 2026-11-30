// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "VRXGameMode.h"

#include "Capture/VRXShotRunner.h"
#include "EngineUtils.h"
#include "Water/VRXWaterLibrary.h"
#include "Weather/VRXWeatherSystem.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "VRXUE5.h"

namespace
{
	/** Water body extent used for the venue, in centimetres. 1.5 km across. */
	constexpr float OceanExtentCm = 150000.0f;
}

AVRXGameMode::AVRXGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AVRXGameMode::StartPlay()
{
	Super::StartPlay();

	// The level is generated headless (-nullrhi), where neither the gerstner GPU wave
	// buffer nor the ocean mesh is rebuilt: the ocean keeps the 200 m mesh it was spawned
	// with while its zone is kilometres wide, which is why water only showed up at the
	// horizon. Both are repaired here, once a real render device exists.
	for (TActorIterator<AWaterBody> It(GetWorld()); It; ++It)
	{
		AWaterBody* WaterBody = *It;
		UVRXWaterLibrary::ConfigureOcean(WaterBody, OceanExtentCm);
		UVRXWaterLibrary::RebuildWaves(WaterBody->GetWaterBodyComponent());
		UVRXWaterLibrary::LogWaterMesh(WaterBody);
	}

	// The weather system is spawned here rather than baked into the level so that a preset
	// can be chosen per run (-VRXWeather=storm) and the level stays purely geometric.
	bool bHasWeather = false;
	for (TActorIterator<AVRXWeatherSystem> It(GetWorld()); It; ++It)
	{
		bHasWeather = true;
		break;
	}

	if (!bHasWeather)
	{
		FActorSpawnParameters WeatherParams;
		WeatherParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<AVRXWeatherSystem>(AVRXWeatherSystem::StaticClass(),
			FTransform::Identity, WeatherParams);
	}

	// Reference screenshots are driven from the running game rather than from a
	// commandlet, because Unreal only renders correctly while the game is ticking.
	if (FParse::Param(FCommandLine::Get(), TEXT("VRXShots")))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AVRXShotRunner* Runner = GetWorld()->SpawnActor<AVRXShotRunner>(
			AVRXShotRunner::StaticClass(), FTransform::Identity, Params);

		if (Runner != nullptr)
		{
			UE_LOG(LogVRX, Log, TEXT("VRX screenshot mode enabled"));
		}
		else
		{
			UE_LOG(LogVRX, Error, TEXT("Failed to spawn the screenshot runner"));
		}
	}
}
