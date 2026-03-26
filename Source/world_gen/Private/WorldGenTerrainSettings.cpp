// Copyright Epic Games, Inc. All Rights Reserved.

#include "WorldGenTerrainSettings.h"

#include "WorldGenBiomeDefinition.h"

float UWorldGenTerrainSettings::GetNorthSouthNormalized(FVector2D const& WorldXY) const
{
	const double SpanY = static_cast<double>(WorldMax.Y) - static_cast<double>(WorldMin.Y);
	if (SpanY <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	const double T = (static_cast<double>(WorldXY.Y) - static_cast<double>(WorldMin.Y)) / SpanY;
	return FMath::Clamp(static_cast<float>(T), 0.f, 1.f);
}

float UWorldGenTerrainSettings::GetDistanceFromCenter(FVector2D const& WorldXY) const
{
	return FVector2D::Distance(WorldXY, WorldCenter);
}

	float UWorldGenTerrainSettings::GetDistanceNormalized(FVector2D const& WorldXY) const
	{
		const float D = GetDistanceFromCenter(WorldXY);
		if (MaxInfluenceRadius <= KINDA_SMALL_NUMBER)
		{
			return 1.f;
		}
		return FMath::Clamp(D / MaxInfluenceRadius, 0.f, 1.f);
	}

float UWorldGenTerrainSettings::GetPreviewQuantizeWorldStep() const
{
	const FVector2D Span = WorldMax - WorldMin;
	const float ShortAxis = FMath::Max(FMath::Min(Span.X, Span.Y), KINDA_SMALL_NUMBER);
	return FMath::Clamp(PreviewVoxelSizeRelativeToMap, 0.000001f, 1.f) * ShortAxis;
}

int32 UWorldGenTerrainSettings::GetNumBiomes() const
{
	return Biomes.Num() + BiomesInline.Num();
}

UWorldGenBiomeDefinition const* UWorldGenTerrainSettings::GetBiomeByIndex(int32 Index) const
{
	if (Index < 0)
	{
		return nullptr;
	}
	if (Index < Biomes.Num())
	{
		return Biomes[Index].Get();
	}
	Index -= Biomes.Num();
	if (Index < BiomesInline.Num())
	{
		return BiomesInline[Index].Get();
	}
	return nullptr;
}
