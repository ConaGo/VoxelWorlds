// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WorldGenTypes.h"

class WORLD_GEN_API FWorldGenNoise
{
public:
	/** Raw Perlin in approximately [-1, 1]. */
	static float Perlin2D(FVector2D const& P);

	/** Layer stack for one biome at world XY. Output roughly in [0,1] before biome amplitude. */
	static float EvaluateLayers(TArrayView<FWorldGenNoiseLayer const> Layers, FVector2D const& WorldXY);

	/**
	 * Single FBM field in [0,1] for biome distribution (Perlin-like regions).
	 * Each biome should use a distinct DistributionOffset for independent patterns.
	 */
	static float FractionalBrownian01(
		FVector2D const& WorldXY,
		float Frequency,
		int32 Octaves,
		float Persistence,
		float Lacunarity,
		FVector2D const& DomainOffset);

	/** Evaluate a single octave stack in [0,1] using the chosen stack mode. */
	static float EvaluateStack01(
		EWorldGenNoiseStackMode StackMode,
		FVector2D const& WorldXY,
		float Frequency,
		int32 Octaves,
		float Persistence,
		float Lacunarity,
		FVector2D const& DomainOffset);
};
