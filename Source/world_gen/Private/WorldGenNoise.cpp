// Copyright Epic Games, Inc. All Rights Reserved.

#include "WorldGenNoise.h"

#include "Math/UnrealMath.h"

namespace WorldGenNoiseInternal
{
	static float StackFBM(FVector2D const& P, FWorldGenNoiseLayer const& Layer);
	static float StackRidged(FVector2D const& P, FWorldGenNoiseLayer const& Layer);
	static float StackBillow(FVector2D const& P, FWorldGenNoiseLayer const& Layer);

	static float EvaluateSingleLayer(FVector2D const& WorldXY, FWorldGenNoiseLayer const& Layer)
	{
		switch (Layer.StackMode)
		{
		case EWorldGenNoiseStackMode::FBM:
			return StackFBM(WorldXY, Layer);
		case EWorldGenNoiseStackMode::Ridged:
			return StackRidged(WorldXY, Layer);
		case EWorldGenNoiseStackMode::Billow:
			return StackBillow(WorldXY, Layer);
		default:
			return StackFBM(WorldXY, Layer);
		}
	}

	static float StackFBM(FVector2D const& P, FWorldGenNoiseLayer const& Layer)
	{
		float Sum = 0.f;
		float Amp = 1.f;
		float Freq = Layer.Frequency;
		float Norm = 0.f;

		const int32 Octaves = FMath::Clamp(Layer.Octaves, 1, 12);
		for (int32 O = 0; O < Octaves; ++O)
		{
			FVector2D const Sample = (P + Layer.DomainOffset) * Freq;
			Sum += FWorldGenNoise::Perlin2D(Sample) * Amp;
			Norm += Amp;
			Amp *= Layer.Persistence;
			Freq *= Layer.Lacunarity;
		}

		return Norm > KINDA_SMALL_NUMBER ? (Sum / Norm) : 0.f;
	}

	static float StackRidged(FVector2D const& P, FWorldGenNoiseLayer const& Layer)
	{
		float Sum = 0.f;
		float Amp = 1.f;
		float Freq = Layer.Frequency;
		float Norm = 0.f;

		const int32 Octaves = FMath::Clamp(Layer.Octaves, 1, 12);
		for (int32 O = 0; O < Octaves; ++O)
		{
			FVector2D const Sample = (P + Layer.DomainOffset) * Freq;
			float N = FWorldGenNoise::Perlin2D(Sample);
			N = 1.f - FMath::Abs(N);
			N *= N;
			Sum += N * Amp;
			Norm += Amp;
			Amp *= Layer.Persistence;
			Freq *= Layer.Lacunarity;
		}

		return Norm > KINDA_SMALL_NUMBER ? (Sum / Norm) : 0.f;
	}

	static float StackBillow(FVector2D const& P, FWorldGenNoiseLayer const& Layer)
	{
		float Sum = 0.f;
		float Amp = 1.f;
		float Freq = Layer.Frequency;
		float Norm = 0.f;

		const int32 Octaves = FMath::Clamp(Layer.Octaves, 1, 12);
		for (int32 O = 0; O < Octaves; ++O)
		{
			FVector2D const Sample = (P + Layer.DomainOffset) * Freq;
			float const N = FMath::Abs(FWorldGenNoise::Perlin2D(Sample));
			Sum += N * Amp;
			Norm += Amp;
			Amp *= Layer.Persistence;
			Freq *= Layer.Lacunarity;
		}

		return Norm > KINDA_SMALL_NUMBER ? (Sum / Norm) : 0.f;
	}
}

float FWorldGenNoise::Perlin2D(FVector2D const& P)
{
	return FMath::PerlinNoise2D(P);
}

float FWorldGenNoise::FractionalBrownian01(
	FVector2D const& WorldXY,
	float Frequency,
	int32 Octaves,
	float Persistence,
	float Lacunarity,
	FVector2D const& DomainOffset)
{
	float Sum = 0.f;
	float Amp = 1.f;
	float Freq = Frequency;
	float Norm = 0.f;

	const int32 OCount = FMath::Clamp(Octaves, 1, 12);
	for (int32 O = 0; O < OCount; ++O)
	{
		FVector2D const Sample = (WorldXY + DomainOffset) * Freq;
		Sum += Perlin2D(Sample) * Amp;
		Norm += Amp;
		Amp *= Persistence;
		Freq *= Lacunarity;
	}

	if (Norm <= KINDA_SMALL_NUMBER)
	{
		return 0.5f;
	}
	const float N = Sum / Norm;
	return FMath::Clamp(N * 0.5f + 0.5f, 0.f, 1.f);
}

float FWorldGenNoise::EvaluateStack01(
	EWorldGenNoiseStackMode StackMode,
	FVector2D const& WorldXY,
	float Frequency,
	int32 Octaves,
	float Persistence,
	float Lacunarity,
	FVector2D const& DomainOffset)
{
	FWorldGenNoiseLayer Layer;
	Layer.DomainOffset = DomainOffset;
	Layer.Frequency = Frequency;
	Layer.Octaves = Octaves;
	Layer.Persistence = Persistence;
	Layer.Lacunarity = Lacunarity;
	Layer.Amplitude = 1.f;
	Layer.StackMode = StackMode;
	Layer.CombineMode = EWorldGenNoiseCombineMode::Add;

	switch (StackMode)
	{
	case EWorldGenNoiseStackMode::FBM:
	{
		// StackFBM returns roughly in [-1, 1]; map to [0, 1].
		const float Raw = WorldGenNoiseInternal::StackFBM(WorldXY, Layer);
		return FMath::Clamp(Raw * 0.5f + 0.5f, 0.f, 1.f);
	}
	case EWorldGenNoiseStackMode::Ridged:
	{
		const float N = WorldGenNoiseInternal::StackRidged(WorldXY, Layer);
		return FMath::Clamp(N, 0.f, 1.f);
	}
	case EWorldGenNoiseStackMode::Billow:
	{
		const float N = WorldGenNoiseInternal::StackBillow(WorldXY, Layer);
		return FMath::Clamp(N, 0.f, 1.f);
	}
	default:
		// Safe fallback to smooth FBM behavior.
	{
		const float Raw = WorldGenNoiseInternal::StackFBM(WorldXY, Layer);
		return FMath::Clamp(Raw * 0.5f + 0.5f, 0.f, 1.f);
	}
	}
}

float FWorldGenNoise::EvaluateLayers(TArrayView<FWorldGenNoiseLayer const> Layers, FVector2D const& WorldXY)
{
	if (Layers.Num() == 0)
	{
		return 0.f;
	}

	float Accum = 0.f;
	bool bAny = false;

	for (FWorldGenNoiseLayer const& Layer : Layers)
	{
		const float Raw = WorldGenNoiseInternal::EvaluateSingleLayer(WorldXY, Layer);
		const float N = FMath::Clamp(Raw * 0.5f + 0.5f, 0.f, 1.f);
		const float Weighted = N * Layer.Amplitude;

		switch (Layer.CombineMode)
		{
		case EWorldGenNoiseCombineMode::Add:
			Accum += Weighted;
			bAny = true;
			break;
		case EWorldGenNoiseCombineMode::Multiply:
			Accum = bAny ? Accum * FMath::Max(Weighted, 0.01f) : Weighted;
			bAny = true;
			break;
		case EWorldGenNoiseCombineMode::Max:
			Accum = bAny ? FMath::Max(Accum, Weighted) : Weighted;
			bAny = true;
			break;
		}
	}

	return FMath::Clamp(Accum, 0.f, 1.f);
}
