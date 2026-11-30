// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Water/VRXWaterLibrary.h"

#include "GerstnerWaterWaves.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "WaterWaves.h"
#include "WaterZoneActor.h"
#include "WaterBodyOceanComponent.h"
#include "Components/PrimitiveComponent.h"
#include "VRXUE5.h"

namespace
{
	UGerstnerWaterWaves* FindGerstnerWaves(UWaterBodyComponent* WaterBodyComponent)
	{
		if (WaterBodyComponent == nullptr)
		{
			return nullptr;
		}

		UWaterWavesBase* WavesBase = WaterBodyComponent->GetWaterWaves();
		if (WavesBase == nullptr)
		{
			return nullptr;
		}

		return Cast<UGerstnerWaterWaves>(WavesBase->GetWaterWaves());
	}
}

void UVRXWaterLibrary::RebuildWaves(UWaterBodyComponent* WaterBodyComponent)
{
	UGerstnerWaterWaves* Waves = FindGerstnerWaves(WaterBodyComponent);
	if (Waves == nullptr)
	{
		UE_LOG(LogVRX, Warning, TEXT("RebuildWaves: no gerstner waves on the water body"));
		return;
	}

	Waves->RecomputeWaves(/*bAllowBPScript*/ false);

	UE_LOG(LogVRX, Log, TEXT("Rebuilt waves: %d components, max height %.1f cm"),
		GetWaveCount(WaterBodyComponent), GetMaxWaveHeight(WaterBodyComponent));
}

int32 UVRXWaterLibrary::GetWaveCount(UWaterBodyComponent* WaterBodyComponent)
{
	const UGerstnerWaterWaves* Waves = FindGerstnerWaves(WaterBodyComponent);
	return Waves ? Waves->GetGerstnerWaves().Num() : 0;
}

float UVRXWaterLibrary::GetMaxWaveHeight(UWaterBodyComponent* WaterBodyComponent)
{
	const UGerstnerWaterWaves* Waves = FindGerstnerWaves(WaterBodyComponent);
	return Waves ? Waves->GetMaxWaveHeight() : 0.0f;
}

bool UVRXWaterLibrary::SetLocalTessellation(AWaterZone* WaterZone, bool bEnabled, float ExtentCm)
{
	if (WaterZone == nullptr)
	{
		return false;
	}

	// These properties are private on AWaterZone, so they are reached by reflection.
	static const FName EnableName(TEXT("bEnableLocalOnlyTessellation"));
	static const FName ExtentName(TEXT("LocalTessellationExtent"));

	FBoolProperty* EnableProperty = FindFProperty<FBoolProperty>(AWaterZone::StaticClass(), EnableName);
	FStructProperty* ExtentProperty = FindFProperty<FStructProperty>(AWaterZone::StaticClass(), ExtentName);

	if (EnableProperty == nullptr || ExtentProperty == nullptr)
	{
		UE_LOG(LogVRX, Warning, TEXT("SetLocalTessellation: properties not found on AWaterZone"));
		return false;
	}

	EnableProperty->SetPropertyValue_InContainer(WaterZone, bEnabled);

	if (FVector* Extent = ExtentProperty->ContainerPtrToValuePtr<FVector>(WaterZone))
	{
		*Extent = FVector(ExtentCm, ExtentCm, ExtentCm);
	}

	UE_LOG(LogVRX, Log, TEXT("Local tessellation %s, extent %.0f cm"),
		bEnabled ? TEXT("on") : TEXT("off"), ExtentCm);
	return true;
}

bool UVRXWaterLibrary::ConfigureOcean(AWaterBody* WaterBody, float ExtentCm)
{
	if (WaterBody == nullptr)
	{
		return false;
	}

	UWaterBodyComponent* Component = WaterBody->GetWaterBodyComponent();
	if (Component == nullptr)
	{
		return false;
	}

	AWaterZone* Zone = Component->GetWaterZone();
	if (Zone == nullptr)
	{
		UE_LOG(LogVRX, Warning, TEXT("ConfigureOcean: water body has no zone"));
		return false;
	}

	const FVector2D Extent(ExtentCm, ExtentCm);

	Zone->SetZoneExtent(Extent);
	Component->SetWaterZoneOverride(Zone);

	if (UWaterBodyOceanComponent* Ocean = Cast<UWaterBodyOceanComponent>(Component))
	{
		Ocean->SetOceanExtent(Extent);
	}

	// Rebuild now that a render device exists.
	Component->UpdateWaterBodyRenderData();

	UE_LOG(LogVRX, Log, TEXT("ConfigureOcean: extent %.0f cm applied"), ExtentCm);
	return true;
}

void UVRXWaterLibrary::LogWaterMesh(AWaterBody* WaterBody)
{
	if (WaterBody == nullptr)
	{
		return;
	}

	UWaterBodyComponent* Component = WaterBody->GetWaterBodyComponent();
	if (Component == nullptr)
	{
		return;
	}

	FVector Origin, Bounds;
	WaterBody->GetActorBounds(/*bOnlyCollidingComponents*/ false, Origin, Bounds);

	UE_LOG(LogVRX, Log, TEXT("Water body bounds: origin %s, extent %s"),
		*Origin.ToString(), *Bounds.ToString());

	if (const AWaterZone* Zone = Component->GetWaterZone())
	{
		const FVector2D ZoneExtent = Zone->GetZoneExtent();
		UE_LOG(LogVRX, Log, TEXT("  zone extent: %.1f x %.1f at %s"),
			ZoneExtent.X, ZoneExtent.Y, *Zone->GetActorLocation().ToString());
	}
	else
	{
		UE_LOG(LogVRX, Warning, TEXT("  water body is not assigned to any zone"));
	}
}
