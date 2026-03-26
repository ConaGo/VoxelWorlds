// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WorldGenTypes.h"
#include "WorldGenBiomeDefinition.generated.h"

class UCurveFloat;

/**
 * Defines one biome: distribution (where it wins) vs height noise (column shape inside the biome).
 */
UCLASS(BlueprintType)
class WORLD_GEN_API UWorldGenBiomeDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome")
	FText DisplayName;

	/** Solid fill color for the biome-distribution editor preview (one distinct color per biome asset). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Preview")
	FLinearColor DistributionPreviewColor = FLinearColor(0.35f, 0.55f, 0.85f);

	/** Written to FWorldGenTerrainSample::TerrainTypeId for the dominant (winning) biome. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome", meta = (ClampMin = "0", ClampMax = "255"))
	uint8 TerrainTypeId = 0;

	// --- Distribution (competition). Winner = argmax(score). Harsh biome borders. ---

	/** Base multiplier for distribution score (before curves and distribution noise). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution",
		meta = (ClampMin = "0.0",
			ToolTip = "Relative weight in the biome competition. Final score is SpawnWeight × curve factors × FBM field. Higher = more area where this biome wins (other things equal)."))
	float SpawnWeight = 1.f;

	/**
	 * Per-biome FBM in [0,1]. Use a unique DistributionOffset per biome so regions look organic / Perlin-like.
	 * Score = SpawnWeight * curves * FractionalBrownian01(...).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution",
		meta = (ClampMin = "0.000001",
			ToolTip = "Spatial frequency of the distribution noise. Larger = smaller patches; smaller = continent-scale blobs. Scaled by Biome Distribution Frequency Scale on terrain settings."))
	float DistributionFrequency = 0.0008f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution",
		meta = (ClampMin = "1", UIMax = "8",
			ToolTip = "Number of octaves in the FBM stack. More octaves = more small detail on top of large shapes."))
	int32 DistributionOctaves = 4;

	/** Shape of the distribution noise stack (FBM = smooth, Ridged = mountain-like, Billow = dune-like). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution")
	EWorldGenNoiseStackMode DistributionStackMode = EWorldGenNoiseStackMode::FBM;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution",
		meta = (ClampMin = "0.0", ClampMax = "1.0",
			ToolTip = "How much each smaller octave contributes. Lower = smoother large-scale dominance; higher = more fine variation."))
	float DistributionPersistence = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution",
		meta = (ClampMin = "1.0",
			ToolTip = "Frequency multiplier from one octave to the next. Typically 2. Higher = more high-frequency detail."))
	float DistributionLacunarity = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution",
		meta = (ToolTip = "Shifts the noise sample in world space (before frequency). Each biome should use different values so their FBM patterns are de-correlated; otherwise one biome can dominate everywhere. Units are world units (same as World Min/Max)."))
	FVector2D DistributionOffset = FVector2D::ZeroVector;

	/**
	 * North–south: evaluate curve at normalized Y (0 = south edge, 1 = north edge of world bounds).
	 * If null, treated as constant 1.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution|Curves")
	TObjectPtr<UCurveFloat> NorthSouthInfluence = nullptr;

	/**
	 * Distance from WorldCenter: evaluate at normalized distance (0 = center, 1 = MaxInfluenceRadius).
	 * If null, treated as constant 1.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Distribution|Curves")
	TObjectPtr<UCurveFloat> DistanceFromCenterInfluence = nullptr;

	// --- Height (only affects terrain elevation; blended smoothly between biomes) ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Height", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeightRemapMin = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Height", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeightRemapMax = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Height")
	TArray<FWorldGenNoiseLayer> NoiseLayers;

	// --- Lakes (optional, only where this biome wins; uses global sea/river rules first) ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes")
	bool bEnableLakes = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes",
		meta = (EditCondition = "bEnableLakes", ClampMin = "0.000001",
			ToolTip = "Spatial scale of lake noise. Lower = larger lakes."))
	float LakeNoiseFrequency = 0.0009f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes", meta = (EditCondition = "bEnableLakes"))
	FVector2D LakeNoiseOffset = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes",
		meta = (EditCondition = "bEnableLakes", ClampMin = "1", UIMax = "8",
			ToolTip = "FBM octaves for lake mask."))
	int32 LakeOctaves = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes",
		meta = (EditCondition = "bEnableLakes", ClampMin = "0.0", ClampMax = "1.0",
			ToolTip = "Lake where FBM value exceeds this threshold (after dominant biome is known)."))
	float LakeThreshold = 0.58f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes",
		meta = (EditCondition = "bEnableLakes", ClampMin = "0.0", ClampMax = "1.0"))
	float LakePersistence = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes",
		meta = (EditCondition = "bEnableLakes", ClampMin = "1.0"))
	float LakeLacunarity = 2.f;

	/** Subtracted from blended height on lake cells (height units). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Biome|Lakes",
		meta = (EditCondition = "bEnableLakes", ClampMin = "0.0"))
	float LakeBedDepth = 0.35f;
};
