// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Capture/VRXCaptureRig.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "RenderCore.h"
#include "RenderingThread.h"
#include "Kismet/KismetMathLibrary.h"
#include "VRXUE5.h"

AVRXCaptureRig::AVRXCaptureRig()
{
	PrimaryActorTick.bCanEverTick = false;

	CaptureComponent = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("CaptureComponent"));
	SetRootComponent(CaptureComponent);

	CaptureComponent->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	CaptureComponent->bCaptureEveryFrame = true;
	CaptureComponent->bCaptureOnMovement = true;
	CaptureComponent->bAlwaysPersistRenderingState = true;
	CaptureComponent->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;

	// Post processing is what makes the shot look like the final game image, and it is
	// mandatory for the camera sensor: the thermal and RGB cameras must see what a
	// player would see.
	CaptureComponent->ShowFlags.SetPostProcessing(true);
	CaptureComponent->ShowFlags.SetAntiAliasing(true);
	CaptureComponent->ShowFlags.SetTemporalAA(true);
	CaptureComponent->ShowFlags.SetAtmosphere(true);
	CaptureComponent->ShowFlags.SetFog(true);
	CaptureComponent->ShowFlags.SetCloud(true);
	// Without the tonemapper the LDR capture source has no valid output and the frame
	// comes back black, even though every other show flag is enabled.
	CaptureComponent->ShowFlags.SetTonemapper(true);
	CaptureComponent->ShowFlags.SetEyeAdaptation(false);

	SetExposureBias(ExposureBias);
}

void AVRXCaptureRig::EnsureRenderTarget()
{
	const bool bSizeChanged = (RenderTarget == nullptr)
		|| (RenderTarget->SizeX != Width)
		|| (RenderTarget->SizeY != Height);

	if (!bSizeChanged)
	{
		return;
	}

	RenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(
		this,
		Width,
		Height,
		ETextureRenderTargetFormat::RTF_RGBA8,
		FLinearColor::Black,
		/*bAutoGenerateMips*/ false
	);

	if (RenderTarget)
	{
		// Magenta is the classic "nothing here" colour; a cleared target makes it obvious
		// whether an exported frame contains real pixels or just the clear colour.
		RenderTarget->ClearColor = bClearTest ? FLinearColor(1.0f, 0.0f, 1.0f, 1.0f) : FLinearColor::Black;
		CaptureComponent->TextureTarget = RenderTarget;
	}
}

void AVRXCaptureRig::SetResolution(int32 InWidth, int32 InHeight)
{
	Width = FMath::Max(InWidth, 16);
	Height = FMath::Max(InHeight, 16);
	EnsureRenderTarget();
}

void AVRXCaptureRig::SetExposureBias(float InBias)
{
	// A scene capture has no eye-adaptation history, so adaptive exposure either blows
	// the frame out or leaves it black. Manual exposure at a given EV100 is both correct
	// for a simulated camera and deterministic between runs.
	FPostProcessSettings& Settings = CaptureComponent->PostProcessSettings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = InBias;
	Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Settings.AutoExposureApplyPhysicalCameraExposure = false;

	ExposureBias = InBias;
}

void AVRXCaptureRig::SetFieldOfView(float InFieldOfView)
{
	FieldOfView = FMath::Clamp(InFieldOfView, 1.0f, 170.0f);
	CaptureComponent->FOVAngle = FieldOfView;
}

void AVRXCaptureRig::LookAt(const FVector& WorldLocation)
{
	const FRotator LookRotation = UKismetMathLibrary::FindLookAtRotation(GetActorLocation(), WorldLocation);
	SetActorRotation(LookRotation);
}

bool AVRXCaptureRig::CaptureToFile(const FString& FilePath)
{
	EnsureRenderTarget();
	if (RenderTarget == nullptr)
	{
		UE_LOG(LogVRX, Error, TEXT("Capture rig has no render target"));
		return false;
	}

	CaptureComponent->FOVAngle = FieldOfView;

	if (bClearTest)
	{
		RenderTarget->ClearColor = FLinearColor(1.0f, 0.0f, 1.0f, 1.0f);
		UKismetRenderingLibrary::ClearRenderTarget2D(this, RenderTarget, FLinearColor(1.0f, 0.0f, 1.0f, 1.0f));
		UKismetRenderingLibrary::ExportRenderTarget(
			this, RenderTarget, FPaths::GetPath(FilePath), FPaths::GetCleanFilename(FilePath));
		UE_LOG(LogVRX, Log, TEXT("Clear test exported to %s"), *FilePath);
		return true;
	}

	// The component captures every frame (bCaptureEveryFrame). The caller positions it and
	// waits a few frames, so by the time we export the render target holds a settled image:
	// Lumen and TAA need history, and auto exposure needs to converge.

	// CaptureScene only enqueues render commands. Without a flush the readback (and the
	// exported PNG) would still contain the previous, empty frame.
	FlushRenderingCommands();

	// Read the pixels back once so the log can report whether the frame is usable.
	FTextureRenderTargetResource* Resource = RenderTarget->GameThread_GetRenderTargetResource();
	if (Resource != nullptr)
	{
		TArray<FColor> Pixels;
		if (Resource->ReadPixels(Pixels) && Pixels.Num() > 0)
		{
			int64 Sum = 0;
			int32 Clipped = 0;
			for (const FColor& Pixel : Pixels)
			{
				Sum += Pixel.R + Pixel.G + Pixel.B;
				if (Pixel.R >= 250 && Pixel.G >= 250 && Pixel.B >= 250)
				{
					++Clipped;
				}
			}
			const float Mean = static_cast<float>(Sum) / static_cast<float>(Pixels.Num() * 3);
			const float ClippedFraction = static_cast<float>(Clipped) / static_cast<float>(Pixels.Num());
			UE_LOG(LogVRX, Log, TEXT("Frame mean %.2f, clipped %.1f%% over %d pixels"),
				Mean, ClippedFraction * 100.0f, Pixels.Num());
		}
	}

	UKismetRenderingLibrary::ExportRenderTarget(
		this, RenderTarget, FPaths::GetPath(FilePath), FPaths::GetCleanFilename(FilePath));

	UE_LOG(LogVRX, Log, TEXT("Captured %dx%d to %s"), Width, Height, *FilePath);
	return true;
}
