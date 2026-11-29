// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "VRXGameMode.generated.h"

/**
 * Default game mode for the VRX-UE5 simulation.
 *
 * The simulation itself is driven by sensor components and the ROS/ArduPilot
 * bridges; this game mode only decides how the session starts. When the process is
 * launched with -VRXShots it starts the reference screenshot runner instead of
 * waiting for user input.
 */
UCLASS()
class VRXUE5_API AVRXGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AVRXGameMode();

	virtual void StartPlay() override;
};
