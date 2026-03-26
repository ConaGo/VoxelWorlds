// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WorldGenTypes.h"

class UWorldGenTerrainSettings;

/** Terrain sampler: harsh biome winner from distribution noise; smooth blended height. */
class WORLD_GEN_API FWorldGenTerrainGenerator
{
public:
	static FWorldGenTerrainSample SampleWorld(
		UWorldGenTerrainSettings const* Settings,
		FVector2D const& WorldXY);

	static void GenerateGrid(
		UWorldGenTerrainSettings const* Settings,
		FIntPoint const Resolution,
		FBox2D const& SampleBounds,
		TArray<FWorldGenTerrainSample>& OutSamples,
		float QuantizeWorldStep = 0.f);

	/** Editor / tooling: height ramp + contours, or harsh biome colors. */
	static void BuildPreviewColors(
		TArray<FWorldGenTerrainSample> const& Samples,
		FIntPoint const& Resolution,
		UWorldGenTerrainSettings const* Settings,
		TArray<FColor>& OutRGBA);
};
