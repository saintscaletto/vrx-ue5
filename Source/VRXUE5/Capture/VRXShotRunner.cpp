// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Capture/VRXShotRunner.h"

#include "Capture/VRXCaptureRig.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/KismetMathLibrary.h"
#include "Engine/GameViewportClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "VRXUE5.h"

namespace
{
	/** Where the engine drops HighResShot output on this platform. */
	FString ScreenshotRoot()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots")));
	}

	/** All PNGs matching the HighResShot naming scheme, newest last. */
	void FindHighResShots(TArray<FString>& OutFiles)
	{
		OutFiles.Reset();

		TArray<FString> Found;
		IFileManager::Get().FindFilesRecursive(
			Found,
			*ScreenshotRoot(),
			TEXT("HighresScreenshot*.png"),
			/*Files*/ true,
			/*Directories*/ false,
			/*bClearFileNames*/ false);

		OutFiles.Append(Found);
		OutFiles.Sort();
	}
}

AVRXShotRunner::AVRXShotRunner()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	OutputDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"), TEXT("VRX"));
}

void AVRXShotRunner::BuildShotList()
{
	Shots.Reset();

	// Sydney Regatta is roughly 2.7 km x 1.6 km in Unreal units, centred near the
	// origin. The water body the course is sailed on lies to the north of the venue.
	auto AddShot = [this](const TCHAR* Name, const FVector& Location, const FVector& LookAt, float Fov)
	{
		FVRXShot& Shot = Shots.AddDefaulted_GetRef();
		Shot.Name = Name;
		Shot.Location = Location;
		Shot.LookAt = LookAt;
		Shot.FieldOfView = Fov;
	};

	// Hero shot: low over the water, looking across the course.
	AddShot(TEXT("01_water_horizon"),
		FVector(-53000.0, 26000.0, 600.0),
		FVector(-56000.0, 70000.0, 200.0),
		55.0f);

	// Towards the sun, to show the specular path and wave shading.
	AddShot(TEXT("02_water_sun"),
		FVector(-53000.0, 26000.0, 700.0),
		FVector(-15000.0, 55000.0, 400.0),
		60.0f);

	// Aerial overview of the venue and the water.
	AddShot(TEXT("03_venue_aerial"),
		FVector(-60000.0, -18000.0, 5500.0),
		FVector(-52000.0, 30000.0, 0.0),
		55.0f);

	// Close to the surface, to show wave shape and detail.
	AddShot(TEXT("04_water_closeup"),
		FVector(-52000.0, 30000.0, 220.0),
		FVector(-49500.0, 39000.0, 60.0),
		65.0f);

	// Wide establishing shot: land, shore and open water together.
	AddShot(TEXT("05_regatta_wide"),
		FVector(-70000.0, 40000.0, 3500.0),
		FVector(-45000.0, -8000.0, 0.0),
		60.0f);
}

void AVRXShotRunner::ApplyShot(const FVRXShot& Shot)
{
	if (ShotCamera == nullptr)
	{
		return;
	}

	ShotCamera->SetActorLocation(Shot.Location);
	ShotCamera->SetActorRotation(UKismetMathLibrary::FindLookAtRotation(Shot.Location, Shot.LookAt));

	if (UCameraComponent* CameraComponent = ShotCamera->GetCameraComponent())
	{
		CameraComponent->SetFieldOfView(Shot.FieldOfView);
	}
}

bool AVRXShotRunner::TryCollectShot(const FString& DestinationPath)
{
	TArray<FString> Current;
	FindHighResShots(Current);

	// Anything not seen before the request is our new image.
	for (const FString& File : Current)
	{
		if (KnownShots.Contains(File))
		{
			continue;
		}

		if (IFileManager::Get().Move(*DestinationPath, *File, /*bReplace*/ true))
		{
			UE_LOG(LogVRX, Log, TEXT("Collected %s"), *DestinationPath);
			return true;
		}

		UE_LOG(LogVRX, Warning, TEXT("Could not move %s to %s"), *File, *DestinationPath);
	}

	return false;
}

void AVRXShotRunner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bFinished)
	{
		return;
	}

	APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();

	// Capturing while shaders are still compiling yields a black frame: the renderer has
	// nothing valid to draw yet. On a cold cache this can take minutes, so wait it out.
	if (GShaderCompilingManager != nullptr && GShaderCompilingManager->IsCompiling())
	{
		if (!bLoggedShaderWait)
		{
			UE_LOG(LogVRX, Log, TEXT("Waiting for %d shader jobs before capturing"),
				GShaderCompilingManager->GetNumRemainingJobs());
			bLoggedShaderWait = true;
		}
		return;
	}

	if (bLoggedShaderWait)
	{
		UE_LOG(LogVRX, Log, TEXT("Shader compilation finished, starting captures"));
		bLoggedShaderWait = false;
	}

	if (ShotCamera == nullptr)
	{
		int32 ActorCount = 0;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			++ActorCount;
		}
		UE_LOG(LogVRX, Log, TEXT("World '%s' has %d actors after %d s"),
			*GetWorld()->GetMapName(), ActorCount, (int32)GetWorld()->GetTimeSeconds());

		BuildShotList();

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ShotCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);

		// -VRXShotNoRig switches to the game viewport capture path, which is useful for
		// isolating renderer problems from the offscreen scene-capture path.
		if (!FParse::Param(FCommandLine::Get(), TEXT("VRXShotNoRig")))
		{
			ShotRig = GetWorld()->SpawnActor<AVRXCaptureRig>(AVRXCaptureRig::StaticClass(), FTransform::Identity, Params);
			if (ShotRig != nullptr)
			{
				ShotRig->SetResolution(Width, Height);
				ShotRig->bClearTest = FParse::Param(FCommandLine::Get(), TEXT("VRXClearTest"));
			}
		}

		if (ShotCamera == nullptr || PlayerController == nullptr)
		{
			UE_LOG(LogVRX, Error, TEXT("Shot runner could not create a camera or find a player controller"));
			bFinished = true;
			return;
		}

		PlayerController->SetViewTarget(ShotCamera);

		FindHighResShots(KnownShots);
		ApplyShot(Shots[0]);

		FramesToWait = WarmUpFrames;
		FrameCounter = 0;
		WarmUpDeadline = FPlatformTime::Seconds() + MinWarmUpSeconds;

		UE_LOG(LogVRX, Log, TEXT("Shot runner warming up for %d frames and at least %.1f s (%d shots)"),
			WarmUpFrames, MinWarmUpSeconds, Shots.Num());
		return;
	}

	// Vulkan pipeline state objects are precached lazily; until that settles every
	// frame comes back black even though shader compilation has finished.
	if (FPlatformTime::Seconds() < WarmUpDeadline)
	{
		++FrameCounter;
		return;
	}

	if (FrameCounter < FramesToWait)
	{
		++FrameCounter;
		return;
	}

	if (ShotIndex >= Shots.Num())
	{
		UE_LOG(LogVRX, Log, TEXT("All %d shots captured in %s"), Shots.Num(), *OutputDirectory);
		bFinished = true;
		FGenericPlatformMisc::RequestExit(false);
		return;
	}

	// Exposure sweep: capture shot 0 at several EV100 values and log the mean luminance,
	// so a good fixed exposure can be chosen from evidence instead of guesswork.
	if (FParse::Param(FCommandLine::Get(), TEXT("VRXExposureSweep")) && ShotRig != nullptr)
	{
		static const float Biases[] = { 6.0f, 9.0f, 11.0f, 13.0f, 15.0f, 17.0f };
		const int32 Count = UE_ARRAY_COUNT(Biases);

		if (SweepIndex < Count)
		{
			const FVRXShot& Reference = Shots[0];

			if (!bShotPositioned)
			{
				ShotRig->SetActorLocation(Reference.Location);
				ShotRig->LookAt(Reference.LookAt);
				ShotRig->SetFieldOfView(Reference.FieldOfView);
				ShotRig->SetExposureBias(Biases[SweepIndex]);
				UE_LOG(LogVRX, Log, TEXT("Sweep bias %.1f"), Biases[SweepIndex]);

				bShotPositioned = true;
				FramesToWait = FrameCounter + 8;
				++FrameCounter;
				return;
			}

			ShotRig->CaptureToFile(FPaths::Combine(OutputDirectory,
				FString::Printf(TEXT("sweep_%02d.png"), SweepIndex)));

			++SweepIndex;
			bShotPositioned = false;
			FramesToWait = FrameCounter + 2;
			++FrameCounter;
			return;
		}

		UE_LOG(LogVRX, Log, TEXT("Exposure sweep finished"));
		bFinished = true;
		FGenericPlatformMisc::RequestExit(false);
		return;
	}

	const FVRXShot& Shot = Shots[ShotIndex];
	const FString Destination = FPaths::Combine(OutputDirectory, Shot.Name + TEXT(".png"));

	if (ShotRig != nullptr)
	{
		// Two phases: position the rig, let it render a few frames, then export. The rig
		// captures every frame, so the render target is only valid after it has rendered
		// the current viewpoint.
		if (!bShotPositioned)
		{
			ShotRig->SetActorLocation(Shot.Location);
			ShotRig->LookAt(Shot.LookAt);
			ShotRig->SetFieldOfView(Shot.FieldOfView);

			bShotPositioned = true;
			FramesToWait = FrameCounter + FramesPerShot;
			++FrameCounter;
			return;
		}

		ShotRig->CaptureToFile(Destination);

		++ShotIndex;
		bShotPositioned = false;
		FramesToWait = FrameCounter + FramesPerShot;
		++FrameCounter;
		return;
	}

	if (!bShotRequested)
	{
		ApplyShot(Shot);

		if (UGameViewportClient* ViewportClient = GetWorld()->GetGameViewport())
		{
			if (FViewport* Viewport = ViewportClient->Viewport)
			{
				const FIntPoint Size = Viewport->GetSizeXY();
				UE_LOG(LogVRX, Log, TEXT("Viewport size %dx%d, player camera at %s"), Size.X, Size.Y,
					*PlayerController->PlayerCameraManager->GetCameraLocation().ToString());
			}
		}

		// HighResShot is the only capture path that produces correct pixels on this
		// Vulkan driver; RequestScreenshot() yields an all-black frame.
		PlayerController->ConsoleCommand(
			FString::Printf(TEXT("HighResShot %dx%d"), Width, Height), /*bWriteToLog*/ false);

		bShotRequested = true;
		CaptureAttempts = 0;
		++FrameCounter;
		return;
	}

	if (TryCollectShot(Destination))
	{
		++ShotIndex;
		bShotRequested = false;
		FramesToWait = FrameCounter + FramesPerShot;
		++FrameCounter;
		return;
	}

	++FrameCounter;
	++CaptureAttempts;

	// A high-res shot takes several frames to render and write out.
	if (CaptureAttempts > MaxCaptureAttempts)
	{
		UE_LOG(LogVRX, Error, TEXT("Timed out waiting for screenshot %s"), *Shot.Name);
		++ShotIndex;
		bShotRequested = false;
		FramesToWait = FrameCounter;
	}
}
