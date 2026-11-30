// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Capture/VRXShotRunner.h"

#include "Capture/VRXCaptureRig.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "GerstnerWaterWaves.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/KismetMathLibrary.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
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

void AVRXShotRunner::DumpWaterParameters()
{
	// The water material lives in the Water plugin's content, which is not reachable from
	// a headless asset query, so its parameters are read from the running world instead.
	for (TActorIterator<AWaterBody> It(GetWorld()); It; ++It)
	{
		UWaterBodyComponent* Component = It->GetWaterBodyComponent();
		if (Component == nullptr)
		{
			continue;
		}

		UMaterialInstanceDynamic* WaterMID = Component->GetWaterMaterialInstance();
		if (WaterMID == nullptr)
		{
			continue;
		}

		UE_LOG(LogVRX, Log, TEXT("Water body '%s' material %s"),
			*It->GetActorLabel(), *WaterMID->GetName());

		// Waves live on the water *actor*, not on the component, so a material swap or a
		// regenerated level can silently drop them and leave a mirror-flat surface.
		if (UWaterWavesBase* WavesBase = It->GetWaterWaves())
		{
			if (const UGerstnerWaterWaves* Gerstner = Cast<UGerstnerWaterWaves>(WavesBase->GetWaterWaves()))
			{
				UE_LOG(LogVRX, Log, TEXT("  gerstner waves: %d, max height %.1f cm"),
					Gerstner->GetGerstnerWaves().Num(), Gerstner->GetMaxWaveHeight());
			}
			else
			{
				UE_LOG(LogVRX, Warning, TEXT("  waves are not gerstner: %s"), *WavesBase->GetName());
			}
		}
		else
		{
			UE_LOG(LogVRX, Warning, TEXT("  no water waves assigned"));
		}

		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Guids;

		WaterMID->GetAllScalarParameterInfo(Infos, Guids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			float Value = 0.0f;
			if (WaterMID->GetScalarParameterValue(Info, Value))
			{
				UE_LOG(LogVRX, Log, TEXT("  scalar %s = %.4f"), *Info.Name.ToString(), Value);
			}
		}

		Infos.Reset();
		Guids.Reset();
		WaterMID->GetAllVectorParameterInfo(Infos, Guids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			FLinearColor Value = FLinearColor::Black;
			if (WaterMID->GetVectorParameterValue(Info, Value))
			{
				UE_LOG(LogVRX, Log, TEXT("  vector %s = %.3f %.3f %.3f %.3f"),
					*Info.Name.ToString(), Value.R, Value.G, Value.B, Value.A);
			}
		}
	}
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

	// With the venue vegetated, the cameras stand off the shore over open water and
	// look back at it: that framing shows the water surface, the shoreline and the
	// canopy in one image, which is what a maritime simulation camera should show.
	AddShot(TEXT("01_water_horizon"),
		FVector(-53000.0, -42000.0, 900.0),
		FVector(-53000.0, -2000.0, 300.0),
		50.0f);

	// Low over the water towards the sun, to show the specular path and wave shading.
	AddShot(TEXT("02_water_sun"),
		FVector(-53000.0, -42000.0, 500.0),
		FVector(-15000.0, -12000.0, 200.0),
		58.0f);

	// Aerial overview: the venue, its vegetation and the water it sits in.
	AddShot(TEXT("03_venue_aerial"),
		FVector(-53000.0, 2000.0, 11000.0),
		FVector(-53000.0, 26000.0, 0.0),
		55.0f);

	// Close to the surface, to show wave shape and detail.
	AddShot(TEXT("04_water_closeup"),
		FVector(-53000.0, -30000.0, 220.0),
		FVector(-50000.0, -8000.0, 80.0),
		65.0f);

	// The competition buoys: a row of six at x = -528 m, y = 186..191 m, which is where
	// the source world puts them. Shot from the west so the row reads side-on.
	AddShot(TEXT("06_course_buoys"),
		FVector(-56800.0, 18850.0, 320.0),
		FVector(-52800.0, 18850.0, 60.0),
		50.0f);

	// The dock area: mooring posts, the antenna mast and the ground stations.
	AddShot(TEXT("07_course_dock"),
		FVector(-55600.0, 17600.0, 900.0),
		FVector(-53700.0, 14500.0, 150.0),
		55.0f);

	// Wide establishing shot from well offshore.
	AddShot(TEXT("05_regatta_wide"),
		FVector(-53000.0, -62000.0, 3000.0),
		FVector(-50000.0, 5000.0, 0.0),
		55.0f);
}

void AVRXShotRunner::ApplyExposure(float EV100)
{
	ExposureBias = EV100;

	if (ShotRig != nullptr)
	{
		ShotRig->SetExposureBias(EV100);
	}

	if (ShotCamera != nullptr)
	{
		if (UCameraComponent* CameraComponent = ShotCamera->GetCameraComponent())
		{
			FPostProcessSettings& Settings = CameraComponent->PostProcessSettings;
			Settings.bOverride_AutoExposureMethod = true;
			Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
			Settings.bOverride_AutoExposureBias = true;
			Settings.AutoExposureBias = EV100;
			Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
			Settings.AutoExposureApplyPhysicalCameraExposure = false;
		}
	}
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

		if (FParse::Param(FCommandLine::Get(), TEXT("VRXWaterParams")))
		{
			DumpWaterParameters();
		}

		// A water surface that renders as pure black means either the single-layer water
		// shading is off or the surface is not being drawn at all. Logging the switch makes
		// that distinction visible instead of guessed.
		IConsoleVariable* SingleLayer = IConsoleManager::Get().FindConsoleVariable(
			TEXT("r.Water.SingleLayer"));
		UE_LOG(LogVRX, Log, TEXT("r.Water.SingleLayer = %d"), SingleLayer ? SingleLayer->GetInt() : -1);

		// -VRXWaterMatTest replaces the water material with an opaque debug material. If the
		// surface becomes visible, the geometry renders and the problem is the water
		// material; if it stays black, the surface itself is not being drawn.
		if (FParse::Param(FCommandLine::Get(), TEXT("VRXWaterMatTest")))
		{
			UMaterialInterface* DebugMaterial = LoadObject<UMaterialInterface>(
				nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

			for (TActorIterator<AWaterBody> It(GetWorld()); It; ++It)
			{
				if (UWaterBodyComponent* Component = It->GetWaterBodyComponent())
				{
					Component->SetWaterMaterial(DebugMaterial);
					UE_LOG(LogVRX, Log, TEXT("Water material overridden for test"));
				}
			}
		}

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
		static const float Biases[] = { 8.0f, 10.0f, 12.0f, 13.0f, 14.0f, 15.0f };
		const int32 Count = UE_ARRAY_COUNT(Biases);

		if (SweepIndex < Count)
		{
			const FVRXShot& Reference = Shots[0];

			if (!bShotPositioned)
			{
				ShotRig->SetActorLocation(Reference.Location);
				ShotRig->LookAt(Reference.LookAt);
				ShotRig->SetFieldOfView(Reference.FieldOfView);
				ApplyExposure(Biases[SweepIndex]);
				UE_LOG(LogVRX, Log, TEXT("Sweep EV100 %.1f"), Biases[SweepIndex]);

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
			ApplyExposure(ExposureBias);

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
