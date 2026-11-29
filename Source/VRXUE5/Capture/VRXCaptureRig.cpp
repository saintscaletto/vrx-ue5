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
	// Scene captures have no auto-exposure history, so auto exposure either blows the
	// frame out or leaves it black. A fixed exposure is both correct for a sensor and
	// deterministic between runs.
	FPostProcessSettings& Settings = CaptureComponent->PostProcessSettings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = InBias;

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
			for (const FColor& Pixel : Pixels)
			{
				Sum += Pixel.R + Pixel.G + Pixel.B;
			}
			const float Mean = static_cast<float>(Sum) / static_cast<float>(Pixels.Num() * 3);
			UE_LOG(LogVRX, Log, TEXT("Frame mean luminance %.2f over %d pixels"), Mean, Pixels.Num());
		}
	}

	UKismetRenderingLibrary::ExportRenderTarget(
		this, RenderTarget, FPaths::GetPath(FilePath), FPaths::GetCleanFilename(FilePath));

	UE_LOG(LogVRX, Log, TEXT("Captured %dx%d to %s"), Width, Height, *FilePath);
	return true;
}
