// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "VRXGameMode.h"

#include "Capture/VRXShotRunner.h"
#include "EngineUtils.h"
#include "Water/VRXWaterLibrary.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "VRXUE5.h"

AVRXGameMode::AVRXGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AVRXGameMode::StartPlay()
{
	Super::StartPlay();

	// The level is generated headless (-nullrhi), where the gerstner GPU wave buffer is
	// never built: RecomputeWaves has nothing to upload to. Rebuild the waves once the game
	// has a real render device, otherwise the water is a mirror-flat sheet.
	for (TActorIterator<AWaterBody> It(GetWorld()); It; ++It)
	{
		UVRXWaterLibrary::RebuildWaves(It->GetWaterBodyComponent());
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
