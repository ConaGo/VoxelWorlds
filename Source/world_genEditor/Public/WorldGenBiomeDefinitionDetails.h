// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

class UTexture2DDynamic;
class UWorldGenBiomeDefinition;
class SWorldGenTerrainPreviewViewport;
class IDetailsView;
class SWorldGenBiomeNoiseEditor;

class FWorldGenBiomeDefinitionDetails final : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance();
	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;

private:
	void RefreshPreview();
	void OnPreviewViewChanged();
	FBox2D BuildCurrentPreviewBounds() const;
	int32 GetDynamicPreviewResolution() const;

	TWeakObjectPtr<UWorldGenBiomeDefinition> BiomeWeak;
	TSharedPtr<SWorldGenTerrainPreviewViewport> PreviewViewport;
	TSharedPtr<class SBox> PreviewSquareBox;
	TSharedPtr<class SImage> PreviewImage;
	TObjectPtr<UTexture2DDynamic> PreviewTexture = nullptr;
	TSharedPtr<struct FSlateDynamicImageBrush> PreviewBrush;
	int32 CachedBrushResolution = 0;
	float BasePreviewExtentWorld = 24000.f;

	bool bPreviewBuildInFlight = false;
	bool bPreviewRefreshQueued = false;
	uint64 RequestedPreviewRevision = 0;

	TSharedPtr<IDetailsView> NestedBiomeDetailsView;

	/** Preview-only voxel size: edge length as fraction of the biome preview's base world extent. */
	float PreviewVoxelSizeRelativeToExtent = 0.001f;

	/** If true, snap preview sampling to a discrete voxel grid. */
	bool bPreviewVoxelized = true;

	/** If true, round preview height to the nearest integer step (256 levels, like quantized terrain height). */
	bool bPreviewDiscreteHeight = false;

	/** If true, swap the left-pane height preview for the new noise editor widget. */
	bool bInlineNoiseEditor = false;

	/** Instance of the inline noise editor shown when `bInlineNoiseEditor` is true. */
	TSharedPtr<SWorldGenBiomeNoiseEditor> InlineNoiseEditor;

	bool bNestedDetailsFinishedDelegateBound = false;
};
