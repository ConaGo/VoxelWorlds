// Copyright Epic Games, Inc. All Rights Reserved.

#include "SWorldGenTerrainPreviewViewport.h"

#include "GenericPlatform/GenericApplicationMessageHandler.h"
#include "Input/Events.h"
#include "Widgets/Layout/SBox.h"

void SWorldGenTerrainPreviewViewport::Construct(const FArguments& InArgs)
{
	ViewportSize = InArgs._ViewportSize;
	OnViewChanged = InArgs._OnViewChanged;
	TSharedRef<SWidget> const Content = InArgs._Content.Widget;

	ChildSlot
		[SNew(SBox)
			 .WidthOverride(ViewportSize)
			 .HeightOverride(ViewportSize)
			 .Clipping(EWidgetClipping::ClipToBounds)
			 .Cursor(EMouseCursor::GrabHand)
				[Content]];
}

float SWorldGenTerrainPreviewViewport::GetViewportSize() const
{
	const FVector2D Size = GetCachedGeometry().GetLocalSize();
	if (Size.X > 1.f && Size.Y > 1.f)
	{
		return FMath::Min(Size.X, Size.Y);
	}
	return ViewportSize;
}

void SWorldGenTerrainPreviewViewport::NotifyViewChanged(bool bForceNotify)
{
	if (!OnViewChanged.IsBound())
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	// Tiny debounce for expensive redraw while dragging.
	if (bForceNotify || (Now - LastNotifySeconds) > 0.06)
	{
		LastNotifySeconds = Now;
		OnViewChanged.Execute();
	}
}

void SWorldGenTerrainPreviewViewport::ApplyZoomFactor(float Factor, FVector2D const& AnchorLocal, bool bForceNotify)
{
	const float OldZoom = Zoom;
	const float NewZoom = FMath::Clamp(Zoom * Factor, 0.125f, 64.f);
	if (!FMath::IsNearlyEqual(NewZoom, OldZoom))
	{
		Zoom = NewZoom;

		// Keep the world point under the anchor fixed when changing zoom.
		const float S = FMath::Max(GetViewportSize(), 1.f);
		const FVector2D AnchorUV(
			FMath::Clamp(AnchorLocal.X / S, 0.f, 1.f),
			FMath::Clamp(AnchorLocal.Y / S, 0.f, 1.f));
		const FVector2D A = AnchorUV - FVector2D(0.5f, 0.5f);
		const float F = NewZoom / OldZoom;
		const FVector2D P = PanPixels / S;
		const FVector2D PNew = A - F * (A - P);
		PanPixels = PNew * S;

		NotifyViewChanged(bForceNotify);
	}
}

void SWorldGenTerrainPreviewViewport::ApplyZoomFactor(float Factor, bool bForceNotify)
{
	const float S = FMath::Max(GetViewportSize(), 1.f);
	ApplyZoomFactor(Factor, FVector2D(S * 0.5f, S * 0.5f), bForceNotify);
}

void SWorldGenTerrainPreviewViewport::SetView(float InZoom, FVector2D const& InPanPixels, bool bForceNotify)
{
	Zoom = FMath::Clamp(InZoom, 0.125f, 64.f);
	PanPixels = InPanPixels;
	NotifyViewChanged(bForceNotify);
}

void SWorldGenTerrainPreviewViewport::ResetView()
{
	Zoom = 1.f;
	PanPixels = FVector2D::ZeroVector;
	NotifyViewChanged(true);
}

void SWorldGenTerrainPreviewViewport::ZoomIn()
{
	ApplyZoomFactor(1.25f, true);
}

void SWorldGenTerrainPreviewViewport::ZoomOut()
{
	ApplyZoomFactor(1.f / 1.25f, true);
}

FReply SWorldGenTerrainPreviewViewport::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const float W = MouseEvent.GetWheelDelta();
	if (!FMath::IsNearlyZero(W))
	{
		const float Factor = FMath::Exp(W * 0.18f);
		const FVector2D AnchorLocal = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		ApplyZoomFactor(Factor, AnchorLocal, true);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SWorldGenTerrainPreviewViewport::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bDragging = true;
		DragStartMouse = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		DragStartPanPixels = PanPixels;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Unhandled();
}

FReply SWorldGenTerrainPreviewViewport::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bDragging && HasMouseCapture())
	{
		const FVector2D Now = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		PanPixels = DragStartPanPixels + (Now - DragStartMouse);
		// Keep dragging lightweight: only update cached viewport transform while dragging.
		// Expensive preview rebuild is triggered when drag ends (mouse up), map-style.
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SWorldGenTerrainPreviewViewport::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && bDragging)
	{
		bDragging = false;
		if (HasMouseCapture())
		{
			NotifyViewChanged(true);
			return FReply::Handled().ReleaseMouseCapture();
		}
		NotifyViewChanged(true);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SWorldGenTerrainPreviewViewport::OnTouchGesture(const FGeometry& MyGeometry, const FPointerEvent& GestureEvent)
{
	if (GestureEvent.GetGestureType() == EGestureEvent::Magnify)
	{
		const float Mag = static_cast<float>(GestureEvent.GetGestureDelta().Y);
		if (!FMath::IsNearlyZero(Mag))
		{
			const float Factor = FMath::Clamp(1.f + Mag * 0.2f, 0.85f, 1.25f);
			const FVector2D AnchorLocal = MyGeometry.AbsoluteToLocal(GestureEvent.GetScreenSpacePosition());
			ApplyZoomFactor(Factor, AnchorLocal, true);
			return FReply::Handled();
		}
	}
	return FReply::Unhandled();
}

FCursorReply SWorldGenTerrainPreviewViewport::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	if (bDragging)
	{
		return FCursorReply::Cursor(EMouseCursor::GrabHandClosed);
	}
	return FCursorReply::Cursor(EMouseCursor::GrabHand);
}
