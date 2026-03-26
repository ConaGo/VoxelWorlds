// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

#include "WorldGenTypes.h"

class UWorldGenBiomeDefinition;
class SWorldGenTerrainPreviewViewport;
class UTexture2DDynamic;
template <typename OptionType>
class SComboBox;

/**
 * Prototype noise editor widget:
 * - Distribution vs selected Height layer preview
 * - Async 2D preview with optional voxelized snapping
 * - Enum choices for noise stack mode (FBM / Ridged / Billow)
 */
class SWorldGenBiomeNoiseEditor final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SWorldGenBiomeNoiseEditor)
		: _BasePreviewExtentWorld(24000.f)
		, _PreviewDiscreteHeight(false)
	{
	}

	SLATE_ARGUMENT(TWeakObjectPtr<UWorldGenBiomeDefinition>, BiomeWeak)
	SLATE_ARGUMENT(float, BasePreviewExtentWorld)
	SLATE_ARGUMENT(bool, PreviewDiscreteHeight)

	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Called by parent when properties are edited elsewhere. */
	void RequestRefreshPreview();

	// Exposed viewport controls so parent UI can keep its zoom feature.
	void ZoomIn();
	void ZoomOut();
	void ResetView();
	void SetView(float InZoom);
	int32 GetCurrentPreviewResolution() const;

	/** Match biome definition preview: round height to integer steps for display. */
	void SetPreviewDiscreteHeight(bool bIn);
	bool GetPreviewDiscreteHeight() const { return bPreviewDiscreteHeight; }

private:
	enum class EEditorMode : uint8
	{
		Distribution,
		HeightLayer
	};

	struct FStackModeOption
	{
		EWorldGenNoiseStackMode Mode = EWorldGenNoiseStackMode::FBM;
		FText Label;
	};

	void RefreshPreview();
	void OnPreviewViewChanged();
	FBox2D BuildCurrentPreviewBounds() const;
	int32 GetDynamicPreviewResolution() const;

	// Simple voxel grid quantization (world-space).
	static FVector2D QuantizeToVoxelCenter(FVector2D const& WorldXY, float Step);

	TWeakObjectPtr<UWorldGenBiomeDefinition> BiomeWeak;

	float BasePreviewExtentWorld = 24000.f;

	EEditorMode Mode = EEditorMode::Distribution;
	int32 SelectedHeightLayerIndex = 0;
	bool bPreviewCombinedHeightLayers = false;

	// Preview discretization.
	bool bPreviewVoxelized = true;
	float PreviewVoxelSizeRelativeToExtent = 0.001f;
	bool bPreviewDiscreteHeight = false;

	// Preview viewport / image.
	TSharedPtr<SWorldGenTerrainPreviewViewport> PreviewViewport;
	TSharedPtr<class SBox> PreviewSquareBox;
	TSharedPtr<class SImage> PreviewImage;

	TObjectPtr<UTexture2DDynamic> PreviewTexture = nullptr;
	TSharedPtr<struct FSlateDynamicImageBrush> PreviewBrush;
	int32 CachedBrushResolution = 0;

	// Enum picker for stack mode (used for both distribution and selected height layer).
	TArray<TSharedPtr<FStackModeOption>> StackModeOptions;
	TSharedPtr<FStackModeOption> SelectedStackModeOption;
	TSharedPtr<SComboBox<TSharedPtr<FStackModeOption>>> StackModeCombo;

	// Async coalescing.
	bool bPreviewBuildInFlight = false;
	bool bPreviewRefreshQueued = false;
	uint64 RequestedPreviewRevision = 0;
};

