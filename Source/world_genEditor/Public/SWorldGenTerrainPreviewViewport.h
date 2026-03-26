// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

/**
 * Interaction viewport for terrain preview: updates logical sample bounds (zoom/pan), not image scaling.
 */
class SWorldGenTerrainPreviewViewport final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SWorldGenTerrainPreviewViewport)
		: _ViewportSize(512.f)
	{
	}

		/** Inner widget (preview image). */
		SLATE_DEFAULT_SLOT(FArguments, Content)

		/** Width/height of visible area in Slate units. */
		SLATE_ARGUMENT(float, ViewportSize)

		/** Called when zoom/pan changes; details panel re-renders with new bounds. */
		SLATE_EVENT(FSimpleDelegate, OnViewChanged)

	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void ResetView();
	void ZoomIn();
	void ZoomOut();
	void SetView(float InZoom, FVector2D const& InPanPixels = FVector2D::ZeroVector, bool bForceNotify = true);

	float GetZoom() const { return Zoom; }
	FVector2D GetPanPixels() const { return PanPixels; }
	float GetViewportSize() const;

	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnTouchGesture(const FGeometry& MyGeometry, const FPointerEvent& GestureEvent) override;

	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	void ApplyZoomFactor(float Factor, FVector2D const& AnchorLocal, bool bForceNotify = false);
	void ApplyZoomFactor(float Factor, bool bForceNotify = false);
	void NotifyViewChanged(bool bForceNotify);

	float ViewportSize = 512.f;
	float Zoom = 1.f;
	FVector2D PanPixels = FVector2D::ZeroVector;

	bool bDragging = false;
	FVector2D DragStartMouse = FVector2D::ZeroVector;
	FVector2D DragStartPanPixels = FVector2D::ZeroVector;

	double LastNotifySeconds = 0.0;
	FSimpleDelegate OnViewChanged;
};
