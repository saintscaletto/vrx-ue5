// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VRXCaptureRig.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/**
 * Offscreen camera rig used for reference screenshots and as the first working
 * "camera sensor" for VRX-UE5.
 *
 * It renders the final LDR colour (post processing included) into a render target
 * and writes it to a PNG, so the result matches what a ROS camera topic would
 * publish rather than what the editor viewport happens to show.
 *
 * This is the seam where the real sensor will sit: the same render target will be
 * read back into sensor_msgs/Image, so only the transport changes later.
 */
UCLASS()
class VRXUE5_API AVRXCaptureRig : public AActor
{
	GENERATED_BODY()

public:
	AVRXCaptureRig();

	/** Render one frame and write it to FilePath (absolute, .png). Returns true on success. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Capture")
	bool CaptureToFile(const FString& FilePath);

	/** Configure resolution. Must be called before the first capture. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Capture")
	void SetResolution(int32 InWidth, int32 InHeight);

	/** Manual exposure in EV100 terms. Daylight is around 13-15. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Capture")
	void SetExposureBias(float InBias);

	/** Horizontal field of view in degrees. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Capture")
	void SetFieldOfView(float InFieldOfView);

	/** Point the rig at a world location. */
	UFUNCTION(BlueprintCallable, Category = "VRX|Capture")
	void LookAt(const FVector& WorldLocation);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VRX|Capture")
	TObjectPtr<USceneCaptureComponent2D> CaptureComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Capture")
	int32 Width = 1920;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Capture")
	int32 Height = 1080;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Capture")
	float FieldOfView = 55.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Capture")
	float ExposureBias = 13.0f;

	/** Number of frames to render before the first capture so temporal effects settle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VRX|Capture")
	int32 WarmUpFrames = 12;

	/** Diagnostic: fill the render target with magenta instead of rendering the scene. */
	bool bClearTest = false;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> RenderTarget;

	void EnsureRenderTarget();
};
