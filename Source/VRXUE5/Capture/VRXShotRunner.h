// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Camera/CameraComponent.h"
#include "VRXShotRunner.generated.h"

class AVRXCaptureRig;
class ACameraActor;
class AVRXCaptureRig;

/** One reference shot: where the camera sits and where it looks. */
USTRUCT()
struct FVRXShot
{
	GENERATED_BODY()

	UPROPERTY()
	FString Name;

	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	FVector LookAt = FVector::ZeroVector;

	UPROPERTY()
	float FieldOfView = 55.0f;
};

/**
 * Drives a scripted series of reference screenshots when the simulator is run with
 * -VRXShots on the command line, then exits.
 *
 * This exists because UE does not render meaningfully inside a commandlet: the
 * screenshots must be taken while the game is actually ticking, with Lumen and TAA
 * history built up over several frames. Each shot therefore waits a number of
 * frames before capturing, which is also how a real sensor would behave.
 */
UCLASS()
class VRXUE5_API AVRXShotRunner : public AActor
{
	GENERATED_BODY()

public:
	AVRXShotRunner();

	virtual void Tick(float DeltaSeconds) override;

	/** Output directory; defaults to <ProjectSaved>/Screenshots/VRX. */
	UPROPERTY()
	FString OutputDirectory;

	UPROPERTY()
	int32 Width = 1920;

	UPROPERTY()
	int32 Height = 1080;

	/** Frames to render before the first capture, so shaders and Lumen settle. */
	UPROPERTY()
	int32 WarmUpFrames = 90;

	/** Manual exposure in EV100. Lower is brighter. */
	UPROPERTY()
	float ExposureBias = 12.0f;

	/** Frames rendered between shots. */
	UPROPERTY()
	int32 FramesPerShot = 8;

	/** Minimum wall-clock warm-up, in seconds, before the first capture. */
	UPROPERTY()
	double MinWarmUpSeconds = 25.0;

private:
	void BuildShotList();
	void ApplyShot(const FVRXShot& Shot);

	/** Apply a manual EV100 exposure to both the capture rig and the view camera. */
	void ApplyExposure(float EV100);

	/** Log the water material instance parameters; diagnostic only. */
	void DumpWaterParameters();
	bool TryCollectShot(const FString& DestinationPath);

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> ShotCamera;

	UPROPERTY(Transient)
	TObjectPtr<AVRXCaptureRig> ShotRig;

	TArray<FVRXShot> Shots;

	/** HighResShot files that existed before the run, so new ones can be identified. */
	TArray<FString> KnownShots;

	int32 ShotIndex = 0;
	int32 SweepIndex = 0;
	int32 FrameCounter = 0;
	int32 FramesToWait = 0;
	double WarmUpDeadline = 0.0;
	int32 CaptureAttempts = 0;
	int32 MaxCaptureAttempts = 240;
	bool bShotRequested = false;
	bool bShotPositioned = false;
	bool bLoggedShaderWait = false;
	bool bFinished = false;
};
