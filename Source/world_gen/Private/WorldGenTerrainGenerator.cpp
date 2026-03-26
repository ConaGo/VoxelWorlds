// Copyright Epic Games, Inc. All Rights Reserved.

#include "WorldGenTerrainGenerator.h"

#include "WorldGenBiomeDefinition.h"
#include "WorldGenNoise.h"
#include "WorldGenTerrainSettings.h"
#include "Async/ParallelFor.h"
#include "Curves/CurveFloat.h"
#include "Curves/CurveLinearColor.h"

namespace WorldGenTerrainGeneratorInternal
{
	static constexpr float SeaEpsilon = 1e-3f;

	static FVector2D QuantizeToVoxelCenter(FVector2D const& WorldXY, float Step)
	{
		const float SafeStep = FMath::Max(Step, 0.0001f);
		return FVector2D(
			(FMath::FloorToFloat(WorldXY.X / SafeStep) + 0.5f) * SafeStep,
			(FMath::FloorToFloat(WorldXY.Y / SafeStep) + 0.5f) * SafeStep);
	}

	static float EvalCurve(UCurveFloat const* Curve, float T)
	{
		if (!Curve)
		{
			return 1.f;
		}
		return FMath::Max(Curve->GetFloatValue(T), 0.f);
	}

	static float BiomeHeight01(UWorldGenBiomeDefinition const* Biome, FVector2D const& WorldXY)
	{
		if (!Biome)
		{
			return 0.f;
		}
		float const H = FWorldGenNoise::EvaluateLayers(Biome->NoiseLayers, WorldXY);
		return FMath::Lerp(Biome->HeightRemapMin, Biome->HeightRemapMax, H);
	}

	static float DistributionField01(
		UWorldGenBiomeDefinition const* Biome,
		FVector2D const& WorldXY,
		float GlobalFreqScale)
	{
		if (!Biome)
		{
			return 0.f;
		}
		// Distribution noise controls *where* the biome wins (competition field),
		// and we support different stack shapes (FBM / Ridged / Billow).
		return FWorldGenNoise::EvaluateStack01(
			Biome->DistributionStackMode,
			WorldXY,
			Biome->DistributionFrequency * GlobalFreqScale,
			Biome->DistributionOctaves,
			Biome->DistributionPersistence,
			Biome->DistributionLacunarity,
			Biome->DistributionOffset);
	}

	/** Blended land height 0..MaxHeight before water / min-land / rivers. */
	static float GetBlendedLandHeight(
		UWorldGenTerrainSettings const* Settings,
		FVector2D const& WorldXY,
		int32& OutDominantBiomeIndex)
	{
		OutDominantBiomeIndex = INDEX_NONE;
		const int32 Num = Settings ? Settings->GetNumBiomes() : 0;
		if (!Settings || Num == 0)
		{
			return 0.f;
		}

		const float NS = Settings->GetNorthSouthNormalized(WorldXY);
		const float DistNorm = Settings->GetDistanceNormalized(WorldXY);

		TArray<float> Scores;
		Scores.SetNumZeroed(Num);

		float SumScores = 0.f;
		int32 ArgMaxIdx = INDEX_NONE;
		float ArgMaxScore = -1.f;

		for (int32 i = 0; i < Num; ++i)
		{
			UWorldGenBiomeDefinition const* Biome = Settings->GetBiomeByIndex(i);
			if (!Biome)
			{
				continue;
			}

			float const Field = DistributionField01(Biome, WorldXY, Settings->BiomeDistributionFrequencyScale);
			float S = Biome->SpawnWeight;
			S *= EvalCurve(Biome->NorthSouthInfluence, NS);
			S *= EvalCurve(Biome->DistanceFromCenterInfluence, DistNorm);
			S *= Field;
			S = FMath::Max(S, 0.f);

			Scores[i] = S;
			SumScores += S;
			if (S > ArgMaxScore)
			{
				ArgMaxScore = S;
				ArgMaxIdx = i;
			}
		}

		if (SumScores <= KINDA_SMALL_NUMBER)
		{
			int32 Valid = 0;
			for (int32 i = 0; i < Num; ++i)
			{
				if (Settings->GetBiomeByIndex(i))
				{
					++Valid;
				}
			}
			const float Fill = Valid > 0 ? 1.f / static_cast<float>(Valid) : 0.f;
			for (int32 i = 0; i < Num; ++i)
			{
				if (Settings->GetBiomeByIndex(i))
				{
					Scores[i] = Fill;
				}
			}
			SumScores = Fill * static_cast<float>(Valid);
			ArgMaxIdx = 0;
			for (int32 i = 1; i < Num; ++i)
			{
				if (Scores[i] > Scores[ArgMaxIdx])
				{
					ArgMaxIdx = i;
				}
			}
		}

		TArray<float> Weights;
		Weights.SetNumZeroed(Num);
		for (int32 i = 0; i < Num; ++i)
		{
			Weights[i] = Scores[i] / SumScores;
		}

		float H01Blend = 0.f;
		for (int32 i = 0; i < Num; ++i)
		{
			UWorldGenBiomeDefinition const* Biome = Settings->GetBiomeByIndex(i);
			if (!Biome)
			{
				continue;
			}
			H01Blend += Weights[i] * BiomeHeight01(Biome, WorldXY);
		}

		const uint8 MaxH = Settings->MaxHeight;
		OutDominantBiomeIndex = ArgMaxIdx;
		return FMath::Clamp(H01Blend * static_cast<float>(MaxH), 0.f, static_cast<float>(MaxH));
	}

	static FVector2D Rotate2D(FVector2D const& V, float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		const float C = FMath::Cos(R);
		const float S = FMath::Sin(R);
		return FVector2D(C * V.X - S * V.Y, S * V.X + C * V.Y);
	}

	static bool IsPointInAnyRiverNetwork(
		FVector2D const& WorldXY,
		UWorldGenTerrainSettings const* Settings)
	{
		if (!Settings || Settings->Rivers.Num() == 0)
		{
			return false;
		}

		const float VoxelWorld = FMath::Max(Settings->HorizontalWorldUnitsPerVoxel, 0.0001f);
		for (FWorldGenRiverNetworkSettings const& River : Settings->Rivers)
		{
			if (!River.bEnabled || River.WidthVoxels <= 0)
			{
				continue;
			}

			// Domain warp creates curved channels.
			const FVector2D WarpP = (WorldXY + River.SeedOffset) * River.WarpFrequency;
			const FVector2D Warp(
				FWorldGenNoise::Perlin2D(WarpP + FVector2D(19.3f, -7.1f)),
				FWorldGenNoise::Perlin2D(WarpP + FVector2D(-11.5f, 13.7f)));
			const FVector2D P = WorldXY + Warp * (River.WarpAmplitudeWorld * River.Curvature);

			// Rotate into river-flow space so channels run globally along one axis.
			const FVector2D R = Rotate2D(P + River.SeedOffset * 0.37f, River.FlowDirectionDeg);

			const float Freq = FMath::Max(River.Frequency, 0.000001f);
			const float N0 = FWorldGenNoise::Perlin2D(FVector2D(R.X * Freq, R.Y * Freq * 0.24f));
			const float N1 = FWorldGenNoise::Perlin2D(FVector2D(R.X * Freq * 1.97f + 11.3f, R.Y * Freq * 0.39f - 5.2f));
			const float N2 = FWorldGenNoise::Perlin2D(FVector2D(R.X * Freq * 0.57f - 17.4f, R.Y * Freq * 0.11f + 23.8f));

			// Ridge field: lower absolute values are channel centers.
			const float Ridge = FMath::Min(FMath::Abs(N0), 0.8f * FMath::Abs(0.7f * N1 + 0.3f * N2));

			// Convert width from voxels -> threshold in ridge-space; density increases channel count.
			const float WidthWorld = static_cast<float>(River.WidthVoxels) * VoxelWorld;
			float Threshold = WidthWorld * Freq * 0.40f;
			Threshold *= FMath::Lerp(0.65f, 2.1f, FMath::Clamp(River.Density, 0.f, 1.f));
			Threshold = FMath::Clamp(Threshold, 0.002f, 0.28f);

			if (Ridge < Threshold)
			{
				return true;
			}
		}
		return false;
	}

	static float LakeField01(UWorldGenBiomeDefinition const* Biome, FVector2D const& WorldXY)
	{
		if (!Biome || !Biome->bEnableLakes)
		{
			return 0.f;
		}
		return FWorldGenNoise::FractionalBrownian01(
			WorldXY,
			Biome->LakeNoiseFrequency,
			Biome->LakeOctaves,
			Biome->LakePersistence,
			Biome->LakeLacunarity,
			Biome->LakeNoiseOffset);
	}

	static FLinearColor SampleHeightRamp(UCurveLinearColor const* Ramp, float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		if (Ramp)
		{
			return Ramp->GetLinearColorValue(T);
		}
		return FMath::Lerp(
			FLinearColor(0.02f, 0.06f, 0.18f),
			FLinearColor(0.92f, 0.95f, 1.f),
			T);
	}

	static FLinearColor BiomeDistributionPreviewColor(UWorldGenTerrainSettings const* Settings, int32 BiomeIndex)
	{
		if (!Settings || BiomeIndex < 0 || BiomeIndex >= Settings->GetNumBiomes())
		{
			return FLinearColor(0.1f, 0.1f, 0.1f);
		}
		UWorldGenBiomeDefinition const* Biome = Settings->GetBiomeByIndex(BiomeIndex);
		if (!Biome)
		{
			return FLinearColor(0.1f, 0.1f, 0.1f);
		}
		return Biome->DistributionPreviewColor;
	}
}

FWorldGenTerrainSample FWorldGenTerrainGenerator::SampleWorld(
	UWorldGenTerrainSettings const* Settings,
	FVector2D const& WorldXY)
{
	FWorldGenTerrainSample Out;
	if (!Settings || Settings->GetNumBiomes() == 0)
	{
		return Out;
	}

	using namespace WorldGenTerrainGeneratorInternal;

	int32 ArgMaxIdx = INDEX_NONE;
	float Blended = GetBlendedLandHeight(Settings, WorldXY, ArgMaxIdx);

	const uint8 MaxH = Settings->MaxHeight;

	Out.DominantBiomeIndex = ArgMaxIdx;
	UWorldGenBiomeDefinition const* Winner = (ArgMaxIdx != INDEX_NONE) ? Settings->GetBiomeByIndex(ArgMaxIdx) : nullptr;
	Out.TerrainTypeId = Winner ? Winner->TerrainTypeId : 0;

	Out.SurfaceWater = EWorldGenSurfaceWater::None;

	bool const bRiver = IsPointInAnyRiverNetwork(WorldXY, Settings);
	if (bRiver)
	{
		Out.SurfaceWater = EWorldGenSurfaceWater::River;
		Blended = 0.f;
	}
	else
	{
		Blended = FMath::Max(Blended, 1.f);
	}

	float const SeaLevelH = Settings->SeaLevelNormalized * static_cast<float>(MaxH);
	if (!bRiver && Settings->bEnableSea && Blended < SeaLevelH - SeaEpsilon)
	{
		Out.SurfaceWater = EWorldGenSurfaceWater::Sea;
	}
	else if (!bRiver && Winner && Winner->bEnableLakes)
	{
		float const LakeN = LakeField01(Winner, WorldXY);
		if (LakeN >= Winner->LakeThreshold)
		{
			Out.SurfaceWater = EWorldGenSurfaceWater::Lake;
			Blended = FMath::Max(0.f, Blended - Winner->LakeBedDepth);
		}
	}

	Out.BlendedHeight = FMath::Clamp(Blended, 0.f, static_cast<float>(MaxH));
	const int32 Rounded = FMath::RoundToInt(Out.BlendedHeight);
	Out.Height = static_cast<uint8>(FMath::Clamp(Rounded, 0, static_cast<int32>(MaxH)));

	return Out;
}

void FWorldGenTerrainGenerator::GenerateGrid(
	UWorldGenTerrainSettings const* Settings,
	FIntPoint const Resolution,
	FBox2D const& SampleBounds,
	TArray<FWorldGenTerrainSample>& OutSamples,
	float QuantizeWorldStep)
{
	const int32 W = FMath::Max(1, Resolution.X);
	const int32 H = FMath::Max(1, Resolution.Y);
	const int32 Count = W * H;
	OutSamples.SetNumUninitialized(Count);

	const FVector2D Min = SampleBounds.Min;
	const FVector2D Max = SampleBounds.Max;
	const FVector2D Extent(Max.X - Min.X, Max.Y - Min.Y);

	auto SampleIndex = [&](int32 Index)
	{
		const int32 Y = Index / W;
		const int32 X = Index - Y * W;
		const float FX = (static_cast<float>(X) + 0.5f) / static_cast<float>(W);
		const float FY = (static_cast<float>(Y) + 0.5f) / static_cast<float>(H);
		FVector2D WorldXY(Min.X + FX * Extent.X, Min.Y + FY * Extent.Y);
		if (QuantizeWorldStep > KINDA_SMALL_NUMBER)
		{
			WorldXY = WorldGenTerrainGeneratorInternal::QuantizeToVoxelCenter(WorldXY, QuantizeWorldStep);
		}
		OutSamples[Index] = SampleWorld(Settings, WorldXY);
	};

	if (Count >= 4096)
	{
		ParallelFor(Count, SampleIndex);
	}
	else
	{
		for (int32 I = 0; I < Count; ++I)
		{
			SampleIndex(I);
		}
	}
}

void FWorldGenTerrainGenerator::BuildPreviewColors(
	TArray<FWorldGenTerrainSample> const& Samples,
	FIntPoint const& Resolution,
	UWorldGenTerrainSettings const* Settings,
	TArray<FColor>& OutRGBA)
{
	using namespace WorldGenTerrainGeneratorInternal;

	const int32 W = FMath::Max(1, Resolution.X);
	const int32 H = FMath::Max(1, Resolution.Y);
	const int32 Count = W * H;
	OutRGBA.SetNumUninitialized(Count);

	if (!Settings || Samples.Num() != Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			OutRGBA[I] = FColor::Black;
		}
		return;
	}

	const uint8 MaxHt = Settings->MaxHeight;
	const float InvMax = MaxHt > 0 ? 1.f / static_cast<float>(MaxHt) : 1.f;

	if (Settings->PreviewMode == EWorldGenTerrainPreviewMode::BiomeDistribution)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			FLinearColor const C = BiomeDistributionPreviewColor(Settings, Samples[I].DominantBiomeIndex);
			OutRGBA[I] = C.ToFColorSRGB();
		}
		return;
	}

	const float Interval = Settings->HeightContourInterval;
	const uint8 Shade = Settings->HeightContourShade;
	const bool bVoxelized = Settings->bPreviewVoxelized;

	// Voxel mode: discrete height layers with crisp integer-change edges.
	// High-res mode: continuous blended height ramp with contour edges only from the chosen contour interval.
	TArray<FLinearColor, TInlineAllocator<256>> QuantizedRamp;
	if (bVoxelized)
	{
		const int32 QuantLevels = FMath::Max(1, static_cast<int32>(MaxHt));
		QuantizedRamp.SetNum(QuantLevels + 1);
		for (int32 L = 0; L <= QuantLevels; ++L)
		{
			const float T = static_cast<float>(L) / static_cast<float>(QuantLevels);
			QuantizedRamp[L] = SampleHeightRamp(Settings->HeightPreviewColorRamp, T);
		}
	}

	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			const int32 I = Y * W + X;

			EWorldGenSurfaceWater const WaterKind = Samples[I].SurfaceWater;

			bool bContour = false;
			FLinearColor Base;

			if (bVoxelized)
			{
				const int32 VoxelHeight = static_cast<int32>(Samples[I].Height);
				const int32 QuantLevels = FMath::Max(1, static_cast<int32>(MaxHt));
				const int32 Layer = FMath::Clamp(VoxelHeight, 0, QuantLevels);
				Base = QuantizedRamp[Layer];

				if (Interval > KINDA_SMALL_NUMBER)
				{
					const int32 CurrentBand = FMath::FloorToInt(static_cast<float>(VoxelHeight) / Interval);
					auto BandAt = [&](int32 PX, int32 PY) -> int32
					{
						if (PX < 0 || PY < 0 || PX >= W || PY >= H)
						{
							return CurrentBand;
						}
						const int32 NeighborHeight = static_cast<int32>(Samples[PY * W + PX].Height);
						return FMath::FloorToInt(static_cast<float>(NeighborHeight) / Interval);
					};

					if (BandAt(X + 1, Y) != CurrentBand || BandAt(X - 1, Y) != CurrentBand || BandAt(X, Y + 1) != CurrentBand || BandAt(X, Y - 1) != CurrentBand)
					{
						bContour = true;
					}
				}

				// Always draw a crisp edge where integer voxel height changes.
				auto HeightAt = [&](int32 PX, int32 PY) -> int32
				{
					if (PX < 0 || PY < 0 || PX >= W || PY >= H)
					{
						return VoxelHeight;
					}
					return static_cast<int32>(Samples[PY * W + PX].Height);
				};
				if (HeightAt(X + 1, Y) != VoxelHeight || HeightAt(X - 1, Y) != VoxelHeight || HeightAt(X, Y + 1) != VoxelHeight || HeightAt(X, Y - 1) != VoxelHeight)
				{
					bContour = true;
				}
			}
			else
			{
				const float Ht = Samples[I].BlendedHeight;
				const float T = MaxHt > 0 ? (Ht / static_cast<float>(MaxHt)) : 0.f;
				Base = SampleHeightRamp(Settings->HeightPreviewColorRamp, T);

				// Contour edges: based on blended height and the chosen contour interval.
				if (Interval > KINDA_SMALL_NUMBER)
				{
					const int32 CurrentBand = FMath::FloorToInt(Ht / Interval);
					auto BandAt = [&](int32 PX, int32 PY) -> int32
					{
						if (PX < 0 || PY < 0 || PX >= W || PY >= H)
						{
							return CurrentBand;
						}
						const float OH = Samples[PY * W + PX].BlendedHeight;
						return FMath::FloorToInt(OH / Interval);
					};

					if (BandAt(X + 1, Y) != CurrentBand || BandAt(X - 1, Y) != CurrentBand || BandAt(X, Y + 1) != CurrentBand || BandAt(X, Y - 1) != CurrentBand)
					{
						bContour = true;
					}
				}
			}

			if (WaterKind != EWorldGenSurfaceWater::None)
			{
				FLinearColor Tint = FLinearColor(0.15f, 0.35f, 0.85f);
				if (WaterKind == EWorldGenSurfaceWater::Sea)
				{
					Tint = FLinearColor(0.05f, 0.2f, 0.55f);
				}
				else if (WaterKind == EWorldGenSurfaceWater::River)
				{
					Tint = FLinearColor(0.2f, 0.45f, 0.95f);
				}
				else if (WaterKind == EWorldGenSurfaceWater::Lake)
				{
					Tint = FLinearColor(0.12f, 0.4f, 0.75f);
				}
				Base = FMath::Lerp(Base, Tint, 0.5f);
			}

			if (bContour)
			{
				const float Darken = FMath::Clamp(Shade / 255.f, 0.f, 1.f);
				Base = FMath::Lerp(Base, FLinearColor::Black, Darken);
			}

			OutRGBA[I] = Base.ToFColorSRGB();
		}
	}
}
