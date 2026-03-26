// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WorldGenTypes.generated.h"

/** How a noise layer contributes to the stacked height field. */
UENUM(BlueprintType)
enum class EWorldGenNoiseCombineMode : uint8
{
	/** Add to running sum (typical FBM stack). */
	Add UMETA(DisplayName = "Add"),
	/** Multiply against running sum (use sparingly; starts from 1 when first multiply layer). */
	Multiply UMETA(DisplayName = "Multiply"),
	/** Take max(running, layer) — good for ridges / plateaus. */
	Max UMETA(DisplayName = "Max"),
};

/** Noise domain used for a single layer. */
UENUM(BlueprintType)
enum class EWorldGenNoiseDomain : uint8
{
	/** Smooth gradient noise (FBM / ridged built from this). */
	Perlin UMETA(DisplayName = "Perlin"),
};

/** Shape of the layered noise stack for one biome. */
UENUM(BlueprintType)
enum class EWorldGenNoiseStackMode : uint8
{
	/** Standard fractal Brownian motion. */
	FBM UMETA(DisplayName = "FBM"),
	/** Ridged multifractal (mountain-like). */
	Ridged UMETA(DisplayName = "Ridged"),
	/** Billowy (absolute value of noise, good for dunes / clouds). */
	Billow UMETA(DisplayName = "Billow"),
};

USTRUCT(BlueprintType)
struct WORLD_GEN_API FWorldGenNoiseLayer
{
	GENERATED_BODY()

	/** Applied before frequency; use to de-correlate layers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	FVector2D DomainOffset = FVector2D::ZeroVector;

	/** Larger = finer detail (world units^-1 style scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (ClampMin = "0.000001"))
	float Frequency = 0.02f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (ClampMin = "1", UIMin = "1", UIMax = "12"))
	int32 Octaves = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Persistence = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (ClampMin = "1.0"))
	float Lacunarity = 2.f;

	/** Scales this layer's contribution before combine. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	float Amplitude = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	EWorldGenNoiseCombineMode CombineMode = EWorldGenNoiseCombineMode::Add;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	EWorldGenNoiseDomain Domain = EWorldGenNoiseDomain::Perlin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	EWorldGenNoiseStackMode StackMode = EWorldGenNoiseStackMode::FBM;
};

UENUM(BlueprintType)
enum class EWorldGenTerrainPreviewMode : uint8
{
	HeightRamp UMETA(DisplayName = "Height (ramp + contours)"),
	BiomeDistribution UMETA(DisplayName = "Biome distribution (harsh)"),
};

/** One river network layer; combine multiple entries for small creeks + larger rivers. */
USTRUCT(BlueprintType)
struct WORLD_GEN_API FWorldGenRiverNetworkSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network")
	bool bEnabled = true;

	/** Visual/debug label in the array. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network")
	FName Name = TEXT("RiverLayer");

	/** Target channel width in voxel columns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network", meta = (ClampMin = "1", UIMax = "64"))
	int32 WidthVoxels = 4;

	/** Base frequency of this network. Lower = longer, continent-like rivers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network", meta = (ClampMin = "0.000001"))
	float Frequency = 0.00006f;

	/** More channels as this increases. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Density = 0.45f;

	/** Curvature strength from domain warp. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network", meta = (ClampMin = "0.0"))
	float Curvature = 1.0f;

	/** Warp noise frequency. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network", meta = (ClampMin = "0.000001"))
	float WarpFrequency = 0.00015f;

	/** Warp amplitude in world units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network", meta = (ClampMin = "0.0"))
	float WarpAmplitudeWorld = 1800.f;

	/** Primary flow direction of this network in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network")
	float FlowDirectionDeg = 25.f;

	/** Offset/seed for de-correlating multiple networks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "River Network")
	FVector2D SeedOffset = FVector2D::ZeroVector;
};

/** Surface water classification (terrain column may still store land height; voxel mapping uses this + height). */
UENUM(BlueprintType)
enum class EWorldGenSurfaceWater : uint8
{
	None UMETA(DisplayName = "None"),
	Sea UMETA(DisplayName = "Sea"),
	River UMETA(DisplayName = "River"),
	Lake UMETA(DisplayName = "Lake"),
};

/** One height + terrain-type sample (uint8 terrain maps to voxel later). */
USTRUCT(BlueprintType)
struct WORLD_GEN_API FWorldGenTerrainSample
{
	GENERATED_BODY()

	/** Vertical column height in voxel layers, 0..MaxHeight (inclusive). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	uint8 Height = 0;

	/** Float height after blending biome height fields (0..MaxHeight). Used for smooth height preview. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	float BlendedHeight = 0.f;

	/** Winner biome index (harsh distribution); INDEX_NONE if invalid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	int32 DominantBiomeIndex = INDEX_NONE;

	/** Dominant biome terrain id (uint8 voxel mapping). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	uint8 TerrainTypeId = 0;

	/** Sea / river / lake surface classification (rivers & sea are global; lakes depend on dominant biome settings). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Water")
	EWorldGenSurfaceWater SurfaceWater = EWorldGenSurfaceWater::None;
};
