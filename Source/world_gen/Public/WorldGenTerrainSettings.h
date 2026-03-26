// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WorldGenTypes.h"
#include "WorldGenTerrainSettings.generated.h"

class UWorldGenBiomeDefinition;
class UCurveLinearColor;

/**
 * World extents, biome list, and editor preview options.
 */
UCLASS(BlueprintType)
class WORLD_GEN_API UWorldGenTerrainSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World")
	FVector2D WorldMin = FVector2D(-51200.f, -51200.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World")
	FVector2D WorldMax = FVector2D(51200.f, 51200.f);

	/** Used by distance-from-center curves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World")
	FVector2D WorldCenter = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World", meta = (ClampMin = "1.0"))
	float MaxInfluenceRadius = 51200.f;

	/** Multiplies every biome's DistributionFrequency (global scale for distribution noise). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World|Distribution",
		meta = (ClampMin = "0.000001",
			ToolTip = "Global multiplier for all biomes' Distribution Frequency. Use this to zoom the whole distribution pattern in or out without editing each biome."))
	float BiomeDistributionFrequencyScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World", meta = (ClampMin = "1", ClampMax = "255"))
	uint8 MaxHeight = 8;

	/** Biomes referenced from separate data assets (listed first in competition order). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biomes", meta = (TitleProperty = "DisplayName"))
	TArray<TObjectPtr<UWorldGenBiomeDefinition>> Biomes;

	/**
	 * Biomes defined inline on this world asset (embedded subobjects). Appended after Biomes for the same competition.
	 * Use + on the array and create a new World Gen Biome Definition; it is stored inside this asset.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Instanced, Category = "Biomes|Embedded", meta = (TitleProperty = "DisplayName"))
	TArray<TObjectPtr<UWorldGenBiomeDefinition>> BiomesInline;

	/** Total count: Biomes entries first, then BiomesInline. */
	int32 GetNumBiomes() const;
	UWorldGenBiomeDefinition const* GetBiomeByIndex(int32 Index) const;

	// --- Global sea (optional) ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World|Sea")
	bool bEnableSea = false;

	/** Land below this normalized height (0 = floor, 1 = MaxHeight) is classified as sea. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World|Sea", meta = (EditCondition = "bEnableSea", ClampMin = "0.0", ClampMax = "1.0"))
	float SeaLevelNormalized = 0.32f;

	// --- Rivers (procedural networks; carve channel columns to height 0) ---

	/** Used to convert Width Voxels on each river into world units (channel half-width = 0.5 * WidthVoxels * this). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World|Rivers", meta = (ClampMin = "0.000001"))
	float HorizontalWorldUnitsPerVoxel = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World|Rivers", meta = (TitleProperty = "Name"))
	TArray<FWorldGenRiverNetworkSettings> Rivers;

	// --- Editor preview ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain Preview")
	EWorldGenTerrainPreviewMode PreviewMode = EWorldGenTerrainPreviewMode::HeightRamp;

	/** If true, terrain preview snaps sampling to the preview voxel grid (discrete voxels). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain Preview")
	bool bPreviewVoxelized = true;

	/**
	 * Edge length of one horizontal preview voxel as a fraction of the shorter world axis (WorldMax - WorldMin).
	 * Example: 0.01 with a 100k-unit world ≈ 1k world units per preview voxel column.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain Preview", meta = (ClampMin = "0.000001", ClampMax = "1.0"))
	float PreviewVoxelSizeRelativeToMap = 0.001f;

	/** World-space step for preview voxel quantization (shorter world axis × PreviewVoxelSizeRelativeToMap). */
	float GetPreviewQuantizeWorldStep() const;

	/** Sampled by normalized height (0 = bottom, 1 = top). If null, a default blue→white ramp is used. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain Preview|Height")
	TObjectPtr<UCurveLinearColor> HeightPreviewColorRamp = nullptr;

	/** Contour spacing in height units (e.g. 1 = line every layer). 0 = no contour lines. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain Preview|Height", meta = (ClampMin = "0.0"))
	float HeightContourInterval = 1.f;

	/** Darkening applied on contour edges (0 = invisible, 255 = black line). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain Preview|Height", meta = (ClampMin = "0", ClampMax = "255"))
	uint8 HeightContourShade = 100;

	float GetNorthSouthNormalized(FVector2D const& WorldXY) const;
	float GetDistanceFromCenter(FVector2D const& WorldXY) const;
	float GetDistanceNormalized(FVector2D const& WorldXY) const;
};
