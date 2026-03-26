// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

class UTexture2DDynamic;
class UWorldGenTerrainSettings;
class SWorldGenTerrainPreviewViewport;
class IDetailsView;

class FWorldGenTerrainSettingsDetails final : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance();

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;

private:
	void RefreshPreview();
	void OnPreviewViewChanged();
	FBox2D BuildCurrentPreviewBounds(UWorldGenTerrainSettings const* Settings) const;
	int32 GetDynamicPreviewResolution() const;

	TWeakObjectPtr<UWorldGenTerrainSettings> SettingsWeak;
	TSharedPtr<class SWorldGenTerrainPreviewViewport> PreviewViewport;
	TSharedPtr<class SBox> PreviewSquareBox;
	TSharedPtr<class SImage> PreviewImage;
	TObjectPtr<UTexture2DDynamic> PreviewTexture = nullptr;
	TSharedPtr<struct FSlateDynamicImageBrush> PreviewBrush;
	int32 CachedBrushResolution = 0;
	FVector2D BasePreviewCenter = FVector2D::ZeroVector;
	FVector2D BasePreviewHalfExtent = FVector2D(1.f, 1.f);
	bool bPreviewBuildInFlight = false;
	bool bPreviewRefreshQueued = false;
	uint64 RequestedPreviewRevision = 0;
	uint64 InFlightPreviewRevision = 0;

	/** Right pane: default property editor (instanced layout avoids split-view recursion). */
	TSharedPtr<IDetailsView> NestedTerrainSettingsDetails;
};
