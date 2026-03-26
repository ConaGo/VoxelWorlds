// Copyright Epic Games, Inc. All Rights Reserved.

#include "WorldGenBiomeDefinitionDetails.h"

#include "Async/Async.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/Texture2DDynamic.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "RenderingThread.h"
#include "Styling/AppStyle.h"
#include "TextureResource.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "SWorldGenTerrainPreviewViewport.h"
#include "SWorldGenBiomeNoiseEditor.h"
#include "WorldGenBiomeDefinition.h"
#include "WorldGenNoise.h"

namespace
{
	class FWorldGenBiomeDefinitionDefaultDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance()
		{
			return MakeShareable(new FWorldGenBiomeDefinitionDefaultDetails);
		}

		void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			// Default property layout; nested IDetailsView uses this to avoid split layout recursion.
		}
	};
}

#define LOCTEXT_NAMESPACE "WorldGenBiomeDefinitionDetails"

TSharedRef<IDetailCustomization> FWorldGenBiomeDefinitionDetails::MakeInstance()
{
	return MakeShareable(new FWorldGenBiomeDefinitionDetails());
}

void FWorldGenBiomeDefinitionDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	if (Objects.Num() == 0 || !Objects[0].IsValid())
	{
		return;
	}

	BiomeWeak = Cast<UWorldGenBiomeDefinition>(Objects[0].Get());
	if (!BiomeWeak.IsValid())
	{
		return;
	}

	DetailBuilder.HideCategory(FName("Biome"));
	DetailBuilder.HideCategory(FName("Biome|Preview"));
	DetailBuilder.HideCategory(FName("Biome|Distribution"));
	DetailBuilder.HideCategory(FName("Biome|Distribution|Curves"));
	DetailBuilder.HideCategory(FName("Biome|Height"));
	DetailBuilder.HideCategory(FName("Biome|Lakes"));
	DetailBuilder.HideCategory(FName("BiomeHeightPreview"));

	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	if (!NestedBiomeDetailsView.IsValid())
	{
		FDetailsViewArgs DetailsArgs;
		DetailsArgs.bUpdatesFromSelection = false;
		DetailsArgs.bLockable = false;
		DetailsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
		DetailsArgs.bAllowSearch = true;
		DetailsArgs.bShowScrollBar = true;
		NestedBiomeDetailsView = PropertyEditor.CreateDetailView(DetailsArgs);
		NestedBiomeDetailsView->RegisterInstancedCustomPropertyLayout(
			UWorldGenBiomeDefinition::StaticClass(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FWorldGenBiomeDefinitionDefaultDetails::MakeInstance));
	}
	NestedBiomeDetailsView->SetObject(BiomeWeak.Get());

	if (!bNestedDetailsFinishedDelegateBound)
	{
		bNestedDetailsFinishedDelegateBound = true;
		NestedBiomeDetailsView->OnFinishedChangingProperties().AddLambda([this](const FPropertyChangedEvent&)
		{
			if (bInlineNoiseEditor)
			{
				if (InlineNoiseEditor.IsValid())
				{
					InlineNoiseEditor->RequestRefreshPreview();
				}
			}
			else
			{
				RefreshPreview();
			}
		});
	}

	IDetailCategoryBuilder& SplitCat = DetailBuilder.EditCategory(
		"WorldGenBiomeSplitLayout",
		LOCTEXT("WorldGenBiomeSplitLayout", "Biome"),
		ECategoryPriority::Important);
	SplitCat.SetSortOrder(-10000);

	SplitCat.AddCustomRow(LOCTEXT("BiomeSplitRow", "Biome"))
		.WholeRowContent()
		.MinDesiredWidth(700.f)
		[
			SNew(SBox)
			.MinDesiredHeight(400.f)
			[
				SNew(SSplitter)
				+ SSplitter::Slot()
				.Value(0.42f)
				[
					SNew(SBox)
					.MinDesiredWidth(260.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						  .AutoHeight()
						  .Padding(0, 4)
						[
							SNew(SHorizontalBox)
							.Visibility_Lambda([this]() -> EVisibility
							{
								return bInlineNoiseEditor ? EVisibility::Collapsed : EVisibility::Visible;
							})
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .VAlign(VAlign_Center)
							  .Padding(0, 0, 8, 0)
							[
								SNew(SCheckBox)
								.ToolTipText(LOCTEXT("InlineNoiseEditorTip", "Swap the height preview for the inline biome noise editor."))
								.IsChecked_Lambda([this]() -> ECheckBoxState
								{
									return bInlineNoiseEditor ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
								})
								.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
								{
									bInlineNoiseEditor = (State == ECheckBoxState::Checked);
									if (InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->SetPreviewDiscreteHeight(bPreviewDiscreteHeight);
									}
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->RequestRefreshPreview();
									}
									else
									{
										RefreshPreview();
									}
								})
								[
									SNew(STextBlock).Text(LOCTEXT("InlineNoiseEditorLabel", "Inline Noise Editor"))
								]
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .Padding(0, 0, 8, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("RefreshBiomePreview", "Refresh"))
								.OnClicked_Lambda([this]() -> FReply
								{
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->RequestRefreshPreview();
									}
									else
									{
										RefreshPreview();
									}
									return FReply::Handled();
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .VAlign(VAlign_Center)
							  .Padding(8, 0, 4, 0)
							[
								SNew(STextBlock).Text(LOCTEXT("BiomePreviewRes", "Resolution"))
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Text_Lambda([this]() -> FText
								{
									const int32 R = (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
										? InlineNoiseEditor->GetCurrentPreviewResolution()
										: GetDynamicPreviewResolution();
									return FText::FromString(FString::Printf(TEXT("%d x %d"), R, R));
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .Padding(12, 0, 4, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("BiomeZoomOutBtn", "-"))
								.ToolTipText(LOCTEXT("BiomeZoomOutTip", "Zoom out"))
								.OnClicked_Lambda([this]() -> FReply
								{
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->ZoomOut();
									}
									else if (PreviewViewport.IsValid())
									{
										PreviewViewport->ZoomOut();
									}
									return FReply::Handled();
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .Padding(0, 0, 4, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("BiomeCenterBtn", "Center"))
								.ToolTipText(LOCTEXT("BiomeCenterTip", "Reset zoom and pan"))
								.OnClicked_Lambda([this]() -> FReply
								{
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->ResetView();
									}
									else if (PreviewViewport.IsValid())
									{
										PreviewViewport->ResetView();
									}
									return FReply::Handled();
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .Padding(8, 0, 2, 0)
							[
								SNew(STextBlock).Text(LOCTEXT("BiomeScaleLabel", "Scale"))
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .Padding(0, 0, 2, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("BiomeMacroBtn", "Macro"))
								.OnClicked_Lambda([this]() -> FReply
								{
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->SetView(0.5f);
									}
									else if (PreviewViewport.IsValid())
									{
										PreviewViewport->SetView(0.5f);
									}
									return FReply::Handled();
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .Padding(0, 0, 2, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("BiomeMesoBtn", "Meso"))
								.OnClicked_Lambda([this]() -> FReply
								{
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->SetView(1.5f);
									}
									else if (PreviewViewport.IsValid())
									{
										PreviewViewport->SetView(1.5f);
									}
									return FReply::Handled();
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .Padding(0, 0, 4, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("BiomeMicroBtn", "Micro"))
								.OnClicked_Lambda([this]() -> FReply
								{
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->SetView(6.f);
									}
									else if (PreviewViewport.IsValid())
									{
										PreviewViewport->SetView(6.f);
									}
									return FReply::Handled();
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							[
								SNew(SButton)
								.Text(LOCTEXT("BiomeZoomInBtn", "+"))
								.ToolTipText(LOCTEXT("BiomeZoomInTip", "Zoom in"))
								.OnClicked_Lambda([this]() -> FReply
								{
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->ZoomIn();
									}
									else if (PreviewViewport.IsValid())
									{
										PreviewViewport->ZoomIn();
									}
									return FReply::Handled();
								})
							]
						]
						+ SVerticalBox::Slot()
						  .AutoHeight()
						  .Padding(0, 2)
						[
							SNew(SHorizontalBox)
							.Visibility_Lambda([this]() -> EVisibility
							{
								return bInlineNoiseEditor ? EVisibility::Collapsed : EVisibility::Visible;
							})
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .VAlign(VAlign_Center)
							  .Padding(0, 0, 8, 0)
							[
								SNew(SCheckBox)
								.ToolTipText(LOCTEXT("BiomeVoxelizedToggleTip", "Show discrete voxels (snap preview sampling) vs high-res continuous image."))
								.IsChecked_Lambda([this]() -> ECheckBoxState
								{
									return bPreviewVoxelized ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
								})
								.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
								{
									bPreviewVoxelized = (State == ECheckBoxState::Checked);
									RefreshPreview();
								})
								[
									SNew(STextBlock)
									.Text(LOCTEXT("BiomeVoxelizedToggleLabel", "Voxelized"))
								]
							]
						]
						+ SVerticalBox::Slot()
						  .AutoHeight()
						  .Padding(0, 2)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .VAlign(VAlign_Center)
							  .Padding(0, 0, 8, 0)
							[
								SNew(SCheckBox)
								.ToolTipText(LOCTEXT("BiomeDiscreteHeightTip", "Quantize preview height to 256 discrete steps (nearest 1/255), matching integer height bands in the gradient."))
								.IsChecked_Lambda([this]() -> ECheckBoxState
								{
									return bPreviewDiscreteHeight ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
								})
								.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
								{
									bPreviewDiscreteHeight = (State == ECheckBoxState::Checked);
									if (InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->SetPreviewDiscreteHeight(bPreviewDiscreteHeight);
									}
									if (bInlineNoiseEditor && InlineNoiseEditor.IsValid())
									{
										InlineNoiseEditor->RequestRefreshPreview();
									}
									else
									{
										RefreshPreview();
									}
								})
								[
									SNew(STextBlock).Text(LOCTEXT("BiomeDiscreteHeightLabel", "Discrete height"))
								]
							]
						]
						+ SVerticalBox::Slot()
						  .AutoHeight()
						  .Padding(0, 2)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .VAlign(VAlign_Center)
							  .Padding(0, 0, 8, 0)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("BiomeVoxelSliderLabel", "Voxel size (vs preview)"))
							]
							+ SHorizontalBox::Slot()
							  .FillWidth(1.f)
							  .VAlign(VAlign_Center)
							  .Padding(0, 0, 8, 0)
							[
								SNew(SSlider)
								.Value_Lambda([this]() -> float
								{
									static constexpr float RelMin = 0.0001f;
									static constexpr float RelMax = 0.5f;
									const float V = FMath::Clamp(PreviewVoxelSizeRelativeToExtent, RelMin, RelMax);
									return (V - RelMin) / (RelMax - RelMin);
								})
								.OnValueChanged_Lambda([this](float Slider01)
								{
									static constexpr float RelMin = 0.0001f;
									static constexpr float RelMax = 0.5f;
									const float T = FMath::Clamp(Slider01, 0.f, 1.f);
									PreviewVoxelSizeRelativeToExtent = FMath::Lerp(RelMin, RelMax, T);
									RefreshPreview();
								})
							]
							+ SHorizontalBox::Slot()
							  .AutoWidth()
							  .VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.MinDesiredWidth(72.f)
								.Text_Lambda([this]() -> FText
								{
									const float Pct = PreviewVoxelSizeRelativeToExtent * 100.f;
									return FText::FromString(FString::Printf(TEXT("%.3g%%"), Pct));
								})
							]
						]
						+ SVerticalBox::Slot()
						  .AutoHeight()
						  .Padding(0, 4)
						[
							SAssignNew(PreviewSquareBox, SBox)
							.HeightOverride_Lambda([this]() -> FOptionalSize
							{
								if (bInlineNoiseEditor)
								{
									// Let the noise editor determine its natural height.
									return FOptionalSize();
								}
								if (PreviewSquareBox.IsValid())
								{
									const FVector2D Size = PreviewSquareBox->GetCachedGeometry().GetLocalSize();
									if (Size.X > 8.f)
									{
										return FOptionalSize(Size.X);
									}
								}
								return FOptionalSize(384.f);
							})
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot()
								  .AutoHeight()
								  [
									SNew(SBox)
									.Visibility_Lambda([this]() -> EVisibility
									{
										return bInlineNoiseEditor ? EVisibility::Collapsed : EVisibility::Visible;
									})
									[
										SAssignNew(PreviewViewport, SWorldGenTerrainPreviewViewport)
										.ViewportSize(384.f)
										.OnViewChanged(FSimpleDelegate::CreateSP(this, &FWorldGenBiomeDefinitionDetails::OnPreviewViewChanged))
										[
											SAssignNew(PreviewImage, SImage)
											.Visibility(EVisibility::HitTestInvisible)
											.Image_Lambda([this]() -> const FSlateBrush*
											{
												if (PreviewBrush.IsValid())
												{
													return PreviewBrush.Get();
												}
												return FAppStyle::GetBrush("Checkerboard");
											})
										]
									]
								  ]
								+ SVerticalBox::Slot()
								  .AutoHeight()
								  [
									SNew(SBox)
									.Visibility_Lambda([this]() -> EVisibility
									{
										return bInlineNoiseEditor ? EVisibility::Visible : EVisibility::Collapsed;
									})
									[
										SAssignNew(InlineNoiseEditor, SWorldGenBiomeNoiseEditor)
										.BiomeWeak(BiomeWeak)
										.BasePreviewExtentWorld(BasePreviewExtentWorld)
										.PreviewDiscreteHeight(bPreviewDiscreteHeight)
									]
								  ]
							]
						]
					]
				]
				+ SSplitter::Slot()
				.Value(0.58f)
				[
					SNew(SBox)
					.MinDesiredWidth(320.f)
					[
						NestedBiomeDetailsView.ToSharedRef()
					]
				]
			]
		];

	RefreshPreview();
}

void FWorldGenBiomeDefinitionDetails::OnPreviewViewChanged()
{
	RefreshPreview();
}

int32 FWorldGenBiomeDefinitionDetails::GetDynamicPreviewResolution() const
{
	float BaseSize = 384.f;
	if (PreviewViewport.IsValid())
	{
		const FVector2D Size = PreviewViewport->GetCachedGeometry().GetLocalSize();
		if (Size.X > 1.f && Size.Y > 1.f)
		{
			BaseSize = FMath::Min(Size.X, Size.Y);
		}
		else
		{
			BaseSize = PreviewViewport->GetViewportSize();
		}
	}
	float ZoomFactor = PreviewViewport.IsValid() ? FMath::Max(1.f, PreviewViewport->GetZoom()) : 1.f;

	int32 Resolution = FMath::Clamp(FMath::RoundToInt(BaseSize * ZoomFactor), 64, 2048);

	if (bPreviewVoxelized)
	{
		const float BaseSpan = 2.f * FMath::Max(BasePreviewExtentWorld, 100.f);
		const float QuantStep = FMath::Max(BaseSpan * PreviewVoxelSizeRelativeToExtent, 0.0001f);

		// Prevent oversampling beyond visible voxel columns; keeps image discrete/crisp.
		const FBox2D Bounds = BuildCurrentPreviewBounds();
		const FVector2D Span = Bounds.Max - Bounds.Min;
		const float VisibleWorldExtent = FMath::Max(1.f, FMath::Min(Span.X, Span.Y));
		const int32 VisibleVoxelColumns = FMath::Max(1, FMath::RoundToInt(VisibleWorldExtent / QuantStep));

		Resolution = FMath::Min(Resolution, VisibleVoxelColumns);
	}

	return Resolution;
}

FBox2D FWorldGenBiomeDefinitionDetails::BuildCurrentPreviewBounds() const
{
	const FVector2D Center = FVector2D::ZeroVector;
	const float Half = FMath::Max(BasePreviewExtentWorld, 100.f);
	FVector2D UseCenter = Center;
	FVector2D UseHalf(Half, Half);

	if (PreviewViewport.IsValid())
	{
		const float Zoom = FMath::Max(PreviewViewport->GetZoom(), 0.125f);
		UseHalf /= Zoom;

		const float VpSize = FMath::Max(PreviewViewport->GetViewportSize(), 1.f);
		const FVector2D PanPx = PreviewViewport->GetPanPixels();
		const FVector2D Pan01(PanPx.X / VpSize, PanPx.Y / VpSize);
		const FVector2D PanWorld(Pan01.X * UseHalf.X * 2.f, Pan01.Y * UseHalf.Y * 2.f);
		UseCenter = Center - PanWorld;

		UseCenter.X = FMath::Clamp(UseCenter.X, -Half + UseHalf.X, Half - UseHalf.X);
		UseCenter.Y = FMath::Clamp(UseCenter.Y, -Half + UseHalf.Y, Half - UseHalf.Y);
	}

	return FBox2D(UseCenter - UseHalf, UseCenter + UseHalf);
}

void FWorldGenBiomeDefinitionDetails::RefreshPreview()
{
	UWorldGenBiomeDefinition* Biome = BiomeWeak.Get();
	if (!Biome || !PreviewImage.IsValid())
	{
		return;
	}

	++RequestedPreviewRevision;
	if (bPreviewBuildInFlight)
	{
		bPreviewRefreshQueued = true;
		return;
	}

	const int32 Res = GetDynamicPreviewResolution();
	const bool bVoxelizedMode = bPreviewVoxelized;
	const bool bDiscreteHeightMode = bPreviewDiscreteHeight;
	const float BaseSpan = 2.f * FMath::Max(BasePreviewExtentWorld, 100.f);
	const float QuantStep = FMath::Max(BaseSpan * PreviewVoxelSizeRelativeToExtent, 0.0001f);

	if (!PreviewTexture || PreviewTexture->SizeX != Res || PreviewTexture->SizeY != Res)
	{
		FTexture2DDynamicCreateInfo CreateInfo(PF_B8G8R8A8);
		CreateInfo.bSRGB = false;
		PreviewTexture = UTexture2DDynamic::Create(Res, Res, CreateInfo);
		if (!PreviewTexture)
		{
			return;
		}
		PreviewTexture->Filter = TF_Nearest;
		PreviewTexture->SRGB = false;
		PreviewTexture->UpdateResource();
		FlushRenderingCommands();
		CachedBrushResolution = 0;
	}

	if (CachedBrushResolution != Res)
	{
		PreviewBrush = MakeShareable(new FSlateDynamicImageBrush(
			PreviewTexture,
			FVector2D(static_cast<float>(Res), static_cast<float>(Res)),
			FName(TEXT("WorldGenBiomePreviewBrush"))));
		CachedBrushResolution = Res;
	}

	PreviewImage->Invalidate(EInvalidateWidgetReason::Layout);

	const FBox2D Bounds = BuildCurrentPreviewBounds();
	const uint64 ThisRevision = RequestedPreviewRevision;
	bPreviewBuildInFlight = true;
	bPreviewRefreshQueued = false;

	TWeakObjectPtr<UWorldGenBiomeDefinition> BiomeForTask = Biome;
	auto QuantizeToVoxelCenter = [](FVector2D const& WorldXY, float Step)
	{
		const float SafeStep = FMath::Max(Step, 0.0001f);
		return FVector2D(
			(FMath::FloorToFloat(WorldXY.X / SafeStep) + 0.5f) * SafeStep,
			(FMath::FloorToFloat(WorldXY.Y / SafeStep) + 0.5f) * SafeStep);
	};

	Async(EAsyncExecution::ThreadPool, [this, BiomeForTask, Res, Bounds, QuantStep, ThisRevision, QuantizeToVoxelCenter, bVoxelizedMode, bDiscreteHeightMode]()
	{
		TArray<FColor> Colors;
		if (UWorldGenBiomeDefinition* B = BiomeForTask.Get())
		{
			Colors.SetNumUninitialized(Res * Res);
			const FVector2D Min = Bounds.Min;
			const FVector2D Max = Bounds.Max;
			for (int32 Y = 0; Y < Res; ++Y)
			{
				for (int32 X = 0; X < Res; ++X)
				{
					const int32 I = Y * Res + X;
					const float U = (static_cast<float>(X) + 0.5f) / static_cast<float>(Res);
					const float V = (static_cast<float>(Y) + 0.5f) / static_cast<float>(Res);
					FVector2D P(FMath::Lerp(Min.X, Max.X, U), FMath::Lerp(Min.Y, Max.Y, V));
					bool bGridEdge = false;
					if (bVoxelizedMode)
					{
						P = QuantizeToVoxelCenter(P, QuantStep);

						const int32 VoxelX = FMath::FloorToInt(P.X / QuantStep);
						const int32 VoxelY = FMath::FloorToInt(P.Y / QuantStep);

						auto NeighborVoxelIndexAt = [&](int32 NX, int32 NY) -> FIntPoint
						{
							if (NX < 0 || NY < 0 || NX >= Res || NY >= Res)
							{
								return FIntPoint(INT32_MIN, INT32_MIN);
							}
							const float NU = (static_cast<float>(NX) + 0.5f) / static_cast<float>(Res);
							const float NV = (static_cast<float>(NY) + 0.5f) / static_cast<float>(Res);
							FVector2D NP(FMath::Lerp(Min.X, Max.X, NU), FMath::Lerp(Min.Y, Max.Y, NV));
							NP = QuantizeToVoxelCenter(NP, QuantStep);
							return FIntPoint(
								FMath::FloorToInt(NP.X / QuantStep),
								FMath::FloorToInt(NP.Y / QuantStep));
						};

						const FIntPoint CurVoxel(VoxelX, VoxelY);
						const FIntPoint Right = NeighborVoxelIndexAt(X + 1, Y);
						const FIntPoint Left = NeighborVoxelIndexAt(X - 1, Y);
						const FIntPoint Up = NeighborVoxelIndexAt(X, Y - 1);
						const FIntPoint Down = NeighborVoxelIndexAt(X, Y + 1);
						if (Right != CurVoxel || Left != CurVoxel || Up != CurVoxel || Down != CurVoxel)
						{
							bGridEdge = true;
						}
					}

					float H = FWorldGenNoise::EvaluateLayers(B->NoiseLayers, P);
					H = FMath::Lerp(B->HeightRemapMin, B->HeightRemapMax, H);
					H = FMath::Clamp(H, 0.f, 1.f);
					if (bDiscreteHeightMode)
					{
						const int32 qi = FMath::Clamp(FMath::RoundToInt(H * 255.f), 0, 255);
						H = static_cast<float>(qi) / 255.f;
					}

					FLinearColor const BaseC = FMath::Lerp(FLinearColor(0.02f, 0.06f, 0.18f), FLinearColor(0.92f, 0.95f, 1.f), H);
					if (bGridEdge)
					{
						Colors[I] = FMath::Lerp(BaseC, FLinearColor::Black, 0.65f).ToFColorSRGB();
					}
					else
					{
						Colors[I] = BaseC.ToFColorSRGB();
					}
				}
			}
		}

		AsyncTask(ENamedThreads::GameThread, [this, Res, ThisRevision, Colors = MoveTemp(Colors)]() mutable
		{
			bPreviewBuildInFlight = false;
			const bool bOutdated = (ThisRevision != RequestedPreviewRevision);
			if (bOutdated || bPreviewRefreshQueued)
			{
				bPreviewRefreshQueued = false;
				RefreshPreview();
				return;
			}

			if (Colors.Num() != Res * Res || !PreviewTexture || PreviewTexture->SizeX != Res || PreviewTexture->SizeY != Res)
			{
				return;
			}

			FTexture2DDynamicResource* TextureResource = static_cast<FTexture2DDynamicResource*>(PreviewTexture->GetResource());
			if (!TextureResource)
			{
				return;
			}

			const int64 ByteCount = static_cast<int64>(Res) * static_cast<int64>(Res) * static_cast<int64>(sizeof(FColor));
			TArray64<uint8> RawData;
			RawData.SetNum(ByteCount);
			FMemory::Memcpy(RawData.GetData(), Colors.GetData(), static_cast<SIZE_T>(ByteCount));

			ENQUEUE_RENDER_COMMAND(WorldGenWriteBiomePreviewTexture)(
				[TextureResource, RawData = MoveTemp(RawData)](FRHICommandListImmediate& RHICmdList)
				{
					TextureResource->WriteRawToTexture_RenderThread(RawData);
				});

			if (PreviewImage.IsValid())
			{
				PreviewImage->Invalidate(EInvalidateWidgetReason::Paint);
			}
		});
	});
}

#undef LOCTEXT_NAMESPACE
