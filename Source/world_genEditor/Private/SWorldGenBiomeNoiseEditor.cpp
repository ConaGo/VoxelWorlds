// Copyright Epic Games, Inc. All Rights Reserved.

#include "SWorldGenBiomeNoiseEditor.h"

#include "Async/Async.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Engine/Texture2DDynamic.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Input/SComboBox.h"

#include "SWorldGenTerrainPreviewViewport.h"
#include "WorldGenBiomeDefinition.h"
#include "WorldGenNoise.h"
#include "WorldGenTypes.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "WorldGenBiomeNoiseEditor"


void SWorldGenBiomeNoiseEditor::Construct(const FArguments& InArgs)
{
	BiomeWeak = InArgs._BiomeWeak;
	BasePreviewExtentWorld = FMath::Max(InArgs._BasePreviewExtentWorld, 1.f);
	bPreviewDiscreteHeight = InArgs._PreviewDiscreteHeight;

	// Stack mode options for the enum picker.
	StackModeOptions.Empty();
	{
		TSharedPtr<FStackModeOption> Opt = MakeShared<FStackModeOption>();
		Opt->Mode = EWorldGenNoiseStackMode::FBM;
		Opt->Label = LOCTEXT("StackModeFBM", "FBM");
		StackModeOptions.Add(Opt);
	}
	{
		TSharedPtr<FStackModeOption> Opt = MakeShared<FStackModeOption>();
		Opt->Mode = EWorldGenNoiseStackMode::Ridged;
		Opt->Label = LOCTEXT("StackModeRidged", "Ridged");
		StackModeOptions.Add(Opt);
	}
	{
		TSharedPtr<FStackModeOption> Opt = MakeShared<FStackModeOption>();
		Opt->Mode = EWorldGenNoiseStackMode::Billow;
		Opt->Label = LOCTEXT("StackModeBillow", "Billow");
		StackModeOptions.Add(Opt);
	}

	auto FindStackOption = [this](EWorldGenNoiseStackMode InMode) -> TSharedPtr<FStackModeOption>
	{
		for (TSharedPtr<FStackModeOption> Opt : StackModeOptions)
		{
			if (Opt.IsValid() && Opt->Mode == InMode)
			{
				return Opt;
			}
		}
		return nullptr;
	};

	auto SyncSelectedStackFromState = [this, FindStackOption]()
	{
		UWorldGenBiomeDefinition* B = BiomeWeak.Get();
		if (!B)
		{
			return;
		}
		if (Mode == EEditorMode::Distribution)
		{
			SelectedStackModeOption = FindStackOption(B->DistributionStackMode);
		}
		else if (B->NoiseLayers.IsValidIndex(SelectedHeightLayerIndex))
		{
			SelectedStackModeOption = FindStackOption(B->NoiseLayers[SelectedHeightLayerIndex].StackMode);
		}
		if (StackModeCombo.IsValid())
		{
			StackModeCombo->SetSelectedItem(SelectedStackModeOption);
		}
	};

	ChildSlot
	[
		SNew(SBox)
		.Clipping(EWidgetClipping::ClipToBounds)
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Top)
		[
			SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		  .AutoHeight()
		  .Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			  .AutoWidth()
			  .VAlign(VAlign_Center)
			  .Padding(0, 0, 8, 0)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() -> ECheckBoxState
				{
					return Mode == EEditorMode::Distribution ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([this, SyncSelectedStackFromState](ECheckBoxState State)
				{
					if (State == ECheckBoxState::Checked)
					{
						Mode = EEditorMode::Distribution;
						SyncSelectedStackFromState();
						RefreshPreview();
					}
				})
				.ToolTipText(LOCTEXT("ModeDistributionTip", "Preview distribution noise stack (biome competition field)."))
				[
					SNew(STextBlock).Text(LOCTEXT("ModeDistribution", "Distribution"))
				]
			]
			+ SHorizontalBox::Slot()
			  .AutoWidth()
			  .VAlign(VAlign_Center)
			  .Padding(0, 0, 12, 0)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() -> ECheckBoxState
				{
					return Mode == EEditorMode::HeightLayer ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([this, SyncSelectedStackFromState](ECheckBoxState State)
				{
					if (State == ECheckBoxState::Checked)
					{
						Mode = EEditorMode::HeightLayer;
						SyncSelectedStackFromState();
						RefreshPreview();
					}
				})
				.ToolTipText(LOCTEXT("ModeHeightTip", "Preview selected height noise layer (biome terrain shape)."))
				[
					SNew(STextBlock).Text(LOCTEXT("ModeHeight", "Height layer"))
				]
			]
			+ SHorizontalBox::Slot()
			  .FillWidth(1.f)
			  .VAlign(VAlign_Center)
			  .Padding(0, 0, 8, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 8, 0)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this]() -> ECheckBoxState
					{
						return bPreviewVoxelized ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
					})
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
					{
						bPreviewVoxelized = (State == ECheckBoxState::Checked);
						RefreshPreview();
					})
					.ToolTipText(LOCTEXT("VoxelizedTip", "Snap preview sampling to a discrete voxel grid."))
					[
						SNew(STextBlock).Text(LOCTEXT("Voxelized", "Voxelized"))
					]
				]
				+ SHorizontalBox::Slot()
				  .FillWidth(1.f)
				[
					SNew(SSlider)
					.Value_Lambda([this]() -> float
					{
						const float RelMin = 0.0001f;
						const float RelMax = 0.5f;
						const float V = FMath::Clamp(PreviewVoxelSizeRelativeToExtent, RelMin, RelMax);
						return (V - RelMin) / (RelMax - RelMin);
					})
					.OnValueChanged_Lambda([this](float Slider01)
					{
						const float RelMin = 0.0001f;
						const float RelMax = 0.5f;
						const float T = FMath::Clamp(Slider01, 0.f, 1.f);
						PreviewVoxelSizeRelativeToExtent = FMath::Lerp(RelMin, RelMax, T);
						RefreshPreview();
					})
				]
			]
		]

		+ SVerticalBox::Slot()
		  .AutoHeight()
		  .Padding(0, 2)
		[
			SNew(SWrapBox)
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(6.f, 2.f))
			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("PresetSmooth", "Smooth"))
				.ToolTipText(LOCTEXT("PresetSmoothTip", "Set a smooth FBM-like shape."))
				.OnClicked_Lambda([this, SyncSelectedStackFromState]()
				{
					if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
					{
						B->Modify();
						if (Mode == EEditorMode::Distribution)
						{
							B->DistributionStackMode = EWorldGenNoiseStackMode::FBM;
							B->DistributionOctaves = 3;
							B->DistributionPersistence = 0.5f;
							B->DistributionLacunarity = 2.0f;
						}
						else if (B->NoiseLayers.IsValidIndex(SelectedHeightLayerIndex))
						{
							FWorldGenNoiseLayer& L = B->NoiseLayers[SelectedHeightLayerIndex];
							L.StackMode = EWorldGenNoiseStackMode::FBM;
							L.Octaves = 4;
							L.Persistence = 0.5f;
							L.Lacunarity = 2.0f;
							L.CombineMode = EWorldGenNoiseCombineMode::Add;
						}
						SyncSelectedStackFromState();
						RefreshPreview();
					}
					return FReply::Handled();
				})
			]
			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("PresetMountains", "Mountains"))
				.ToolTipText(LOCTEXT("PresetMountainsTip", "Set a ridged, mountain-like shape."))
				.OnClicked_Lambda([this, SyncSelectedStackFromState]()
				{
					if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
					{
						B->Modify();
						if (Mode == EEditorMode::Distribution)
						{
							B->DistributionStackMode = EWorldGenNoiseStackMode::Ridged;
							B->DistributionOctaves = 5;
							B->DistributionPersistence = 0.45f;
							B->DistributionLacunarity = 2.2f;
						}
						else if (B->NoiseLayers.IsValidIndex(SelectedHeightLayerIndex))
						{
							FWorldGenNoiseLayer& L = B->NoiseLayers[SelectedHeightLayerIndex];
							L.StackMode = EWorldGenNoiseStackMode::Ridged;
							L.Octaves = 5;
							L.Persistence = 0.45f;
							L.Lacunarity = 2.2f;
							L.CombineMode = EWorldGenNoiseCombineMode::Max;
						}
						SyncSelectedStackFromState();
						RefreshPreview();
					}
					return FReply::Handled();
				})
			]
			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("PresetDunes", "Dunes"))
				.ToolTipText(LOCTEXT("PresetDunesTip", "Set a billowy, dune-like shape."))
				.OnClicked_Lambda([this, SyncSelectedStackFromState]()
				{
					if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
					{
						B->Modify();
						if (Mode == EEditorMode::Distribution)
						{
							B->DistributionStackMode = EWorldGenNoiseStackMode::Billow;
							B->DistributionOctaves = 4;
							B->DistributionPersistence = 0.6f;
							B->DistributionLacunarity = 2.0f;
						}
						else if (B->NoiseLayers.IsValidIndex(SelectedHeightLayerIndex))
						{
							FWorldGenNoiseLayer& L = B->NoiseLayers[SelectedHeightLayerIndex];
							L.StackMode = EWorldGenNoiseStackMode::Billow;
							L.Octaves = 4;
							L.Persistence = 0.6f;
							L.Lacunarity = 2.0f;
							L.CombineMode = EWorldGenNoiseCombineMode::Add;
						}
						SyncSelectedStackFromState();
						RefreshPreview();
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
			+ SHorizontalBox::Slot()
			  .AutoWidth()
			  .VAlign(VAlign_Center)
			  .Padding(0, 0, 8, 0)
			[
				SNew(STextBlock).Text(LOCTEXT("StackModeLabel", "Stack"))
			]
			+ SHorizontalBox::Slot()
			  .FillWidth(1.f)
			[
				SAssignNew(StackModeCombo, SComboBox<TSharedPtr<FStackModeOption>>)
				.OptionsSource(&StackModeOptions)
				.InitiallySelectedItem(FindStackOption(EWorldGenNoiseStackMode::FBM))
				.OnGenerateWidget_Lambda([this](TSharedPtr<FStackModeOption> Item)
				{
					return SNew(STextBlock).Text(Item->Label);
				})
				.OnSelectionChanged_Lambda([this, FindStackOption](TSharedPtr<FStackModeOption> NewItem, ESelectInfo::Type)
				{
					if (!NewItem.IsValid())
					{
						return;
					}
					UWorldGenBiomeDefinition* B = BiomeWeak.Get();
					if (!B)
					{
						return;
					}
					B->Modify();
					if (Mode == EEditorMode::Distribution)
					{
						B->DistributionStackMode = NewItem->Mode;
					}
					else if (B->NoiseLayers.IsValidIndex(SelectedHeightLayerIndex))
					{
						B->NoiseLayers[SelectedHeightLayerIndex].StackMode = NewItem->Mode;
					}
					SelectedStackModeOption = NewItem;
					RefreshPreview();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						return SelectedStackModeOption.IsValid() ? SelectedStackModeOption->Label : FText::GetEmpty();
					})
				]
			]
		]

		+ SVerticalBox::Slot()
		  .AutoHeight()
		  .Padding(0, 2)
		[
			SNew(SVerticalBox)
			.Visibility_Lambda([this]()
			{
				return Mode == EEditorMode::HeightLayer ? EVisibility::Visible : EVisibility::Collapsed;
			})
			+ SVerticalBox::Slot()
			  .AutoHeight()
			  .Padding(0, 0, 0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 8, 0)
				[
					SNew(STextBlock).Text(LOCTEXT("LayerLabel", "Layer"))
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 12, 0)
				[
					SNew(SNumericEntryBox<int32>)
					.MinValue(0)
					.MaxValue_Lambda([this]() -> TOptional<int32>
					{
						if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
						{
							return FMath::Max(0, B->NoiseLayers.Num() - 1);
						}
						return TOptional<int32>();
					})
					.Value_Lambda([this]() -> TOptional<int32>
					{
						return SelectedHeightLayerIndex;
					})
					.OnValueCommitted_Lambda([this, SyncSelectedStackFromState](int32 NewIndex, ETextCommit::Type)
					{
						UWorldGenBiomeDefinition* B = BiomeWeak.Get();
						if (!B || !B->NoiseLayers.IsValidIndex(NewIndex))
						{
							return;
						}
						SelectedHeightLayerIndex = NewIndex;
						SyncSelectedStackFromState();
						RefreshPreview();
					})
				]
			]
			+ SVerticalBox::Slot()
			  .AutoHeight()
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() -> ECheckBoxState
				{
					return bPreviewCombinedHeightLayers ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
				{
					bPreviewCombinedHeightLayers = (State == ECheckBoxState::Checked);
					RefreshPreview();
				})
				.ToolTipText(LOCTEXT("CombinedTip", "If enabled, preview the combined height noise from all layers."))
				[
					SNew(STextBlock).Text(LOCTEXT("CombinedHeight", "Combined view"))
				]
			]

			+ SVerticalBox::Slot()
			  .AutoHeight()
			  .Padding(0, 3, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 8, 0)
				[
					SNew(STextBlock).Text(LOCTEXT("RemapMinLabel", "Remap Min"))
				]
				+ SHorizontalBox::Slot()
				  .FillWidth(1.f)
				[
					SNew(SSlider)
					.Value_Lambda([this]() -> float
					{
						if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
						{
							return B->HeightRemapMin;
						}
						return 0.f;
					})
					.OnValueChanged_Lambda([this](float NewValue)
					{
						if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
						{
							B->Modify();
							B->HeightRemapMin = FMath::Clamp(NewValue, 0.f, B->HeightRemapMax);
							RefreshPreview();
						}
					})
				]
			]

			+ SVerticalBox::Slot()
			  .AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 8, 0)
				[
					SNew(STextBlock).Text(LOCTEXT("RemapMaxLabel", "Remap Max"))
				]
				+ SHorizontalBox::Slot()
				  .FillWidth(1.f)
				[
					SNew(SSlider)
					.Value_Lambda([this]() -> float
					{
						if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
						{
							return B->HeightRemapMax;
						}
						return 1.f;
					})
					.OnValueChanged_Lambda([this](float NewValue)
					{
						if (UWorldGenBiomeDefinition* B = BiomeWeak.Get())
						{
							B->Modify();
							B->HeightRemapMax = FMath::Clamp(NewValue, B->HeightRemapMin, 1.f);
							RefreshPreview();
						}
					})
				]
			]
		]

		+ SVerticalBox::Slot()
		  .AutoHeight()
		  .Padding(0, 4)
		[
			SAssignNew(PreviewViewport, SWorldGenTerrainPreviewViewport)
			.ViewportSize(384.f)
			.OnViewChanged(FSimpleDelegate::CreateSP(this, &SWorldGenBiomeNoiseEditor::OnPreviewViewChanged))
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
	];

	SyncSelectedStackFromState();

	RefreshPreview();
}

void SWorldGenBiomeNoiseEditor::RequestRefreshPreview()
{
	RefreshPreview();
}

void SWorldGenBiomeNoiseEditor::SetPreviewDiscreteHeight(bool bIn)
{
	if (bPreviewDiscreteHeight == bIn)
	{
		return;
	}
	bPreviewDiscreteHeight = bIn;
	RequestRefreshPreview();
}

void SWorldGenBiomeNoiseEditor::ZoomIn()
{
	if (PreviewViewport.IsValid())
	{
		PreviewViewport->ZoomIn();
	}
}

void SWorldGenBiomeNoiseEditor::ZoomOut()
{
	if (PreviewViewport.IsValid())
	{
		PreviewViewport->ZoomOut();
	}
}

void SWorldGenBiomeNoiseEditor::ResetView()
{
	if (PreviewViewport.IsValid())
	{
		PreviewViewport->ResetView();
	}
}

void SWorldGenBiomeNoiseEditor::SetView(float InZoom)
{
	if (PreviewViewport.IsValid())
	{
		PreviewViewport->SetView(InZoom);
	}
}

int32 SWorldGenBiomeNoiseEditor::GetCurrentPreviewResolution() const
{
	return GetDynamicPreviewResolution();
}

void SWorldGenBiomeNoiseEditor::OnPreviewViewChanged()
{
	RefreshPreview();
}

FVector2D SWorldGenBiomeNoiseEditor::QuantizeToVoxelCenter(FVector2D const& WorldXY, float Step)
{
	const float SafeStep = FMath::Max(Step, 0.0001f);
	return FVector2D(
		(FMath::FloorToFloat(WorldXY.X / SafeStep) + 0.5f) * SafeStep,
		(FMath::FloorToFloat(WorldXY.Y / SafeStep) + 0.5f) * SafeStep);
}

FBox2D SWorldGenBiomeNoiseEditor::BuildCurrentPreviewBounds() const
{
	// Use a symmetric viewport around origin. We intentionally keep this prototype simple.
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

int32 SWorldGenBiomeNoiseEditor::GetDynamicPreviewResolution() const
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

	const float ZoomFactor = PreviewViewport.IsValid() ? FMath::Max(1.f, PreviewViewport->GetZoom()) : 1.f;
	int32 Resolution = FMath::Clamp(FMath::RoundToInt(BaseSize * ZoomFactor), 64, 2048);

	if (bPreviewVoxelized)
	{
		const float Half = FMath::Max(BasePreviewExtentWorld, 100.f);
		const float BaseSpan = 2.f * Half;
		const float QuantStep = FMath::Max(BaseSpan * PreviewVoxelSizeRelativeToExtent, 0.0001f);

		const FBox2D Bounds = BuildCurrentPreviewBounds();
		const FVector2D Span = Bounds.Max - Bounds.Min;
		const float VisibleWorldExtent = FMath::Max(1.f, FMath::Min(Span.X, Span.Y));
		const int32 VisibleVoxelColumns = FMath::Max(1, FMath::RoundToInt(VisibleWorldExtent / QuantStep));
		Resolution = FMath::Min(Resolution, VisibleVoxelColumns);
	}

	return Resolution;
}

void SWorldGenBiomeNoiseEditor::RefreshPreview()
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

	// Ensure texture exists / correct resolution (game thread).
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
			FName(TEXT("WorldGenBiomeNoiseEditorPreviewBrush"))));
		CachedBrushResolution = Res;
	}

	PreviewImage->Invalidate(EInvalidateWidgetReason::Layout);

	const FBox2D Bounds = BuildCurrentPreviewBounds();
	const uint64 ThisRevision = RequestedPreviewRevision;
	bPreviewBuildInFlight = true;
	bPreviewRefreshQueued = false;

	const bool bVoxelizedMode = bPreviewVoxelized;
	const float BaseSpan = 2.f * FMath::Max(BasePreviewExtentWorld, 100.f);
	const float QuantStep = FMath::Max(BaseSpan * PreviewVoxelSizeRelativeToExtent, 0.0001f);
	const float MinX = Bounds.Min.X;
	const float MinY = Bounds.Min.Y;
	const float MaxX = Bounds.Max.X;
	const float MaxY = Bounds.Max.Y;

	const int32 LocalSelectedLayer = SelectedHeightLayerIndex;
	const bool bCombined = bPreviewCombinedHeightLayers;
	const bool bDistributionMode = (Mode == EEditorMode::Distribution);
	const bool bDiscreteHeightMode = bPreviewDiscreteHeight;
	const EWorldGenNoiseStackMode LocalDistributionMode = Biome->DistributionStackMode;

	TWeakObjectPtr<UWorldGenBiomeDefinition> BiomeForTask = Biome;

	Async(EAsyncExecution::ThreadPool, [this, BiomeForTask, Res, ThisRevision, bVoxelizedMode, QuantStep, MinX, MinY, MaxX, MaxY, LocalSelectedLayer, bCombined, bDistributionMode, bDiscreteHeightMode, LocalDistributionMode]()
	{
		TArray<FColor> Colors;
		Colors.SetNumUninitialized(Res * Res);

		if (UWorldGenBiomeDefinition* B = BiomeForTask.Get())
		{
			auto SamplePoint = [&](int32 X, int32 Y) -> FVector2D
			{
				const float U = (static_cast<float>(X) + 0.5f) / static_cast<float>(Res);
				const float V = (static_cast<float>(Y) + 0.5f) / static_cast<float>(Res);
				return FVector2D(FMath::Lerp(MinX, MaxX, U), FMath::Lerp(MinY, MaxY, V));
			};

			for (int32 Y = 0; Y < Res; ++Y)
			{
				for (int32 X = 0; X < Res; ++X)
				{
					const int32 I = Y * Res + X;

					FVector2D P = SamplePoint(X, Y);
					int32 VoxelX = 0;
					int32 VoxelY = 0;
					bool bGridEdge = false;

					if (bVoxelizedMode)
					{
						P = QuantizeToVoxelCenter(P, QuantStep);
						VoxelX = FMath::FloorToInt(P.X / QuantStep);
						VoxelY = FMath::FloorToInt(P.Y / QuantStep);

						auto NeighborVoxelIndexAt = [&](int32 NX, int32 NY) -> FIntPoint
						{
							if (NX < 0 || NY < 0 || NX >= Res || NY >= Res)
							{
								return FIntPoint(INT32_MIN, INT32_MIN);
							}
							const FVector2D NP = SamplePoint(NX, NY);
							const FVector2D QNP = QuantizeToVoxelCenter(NP, QuantStep);
							return FIntPoint(
								FMath::FloorToInt(QNP.X / QuantStep),
								FMath::FloorToInt(QNP.Y / QuantStep));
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

					float N01 = 0.f;
					if (bDistributionMode)
					{
						// Preview distribution noise stack shape only.
						N01 = FWorldGenNoise::EvaluateStack01(
							LocalDistributionMode,
							P,
							B->DistributionFrequency,
							B->DistributionOctaves,
							B->DistributionPersistence,
							B->DistributionLacunarity,
							B->DistributionOffset);
					}
					else
					{
						if (bCombined)
						{
							N01 = FWorldGenNoise::EvaluateLayers(B->NoiseLayers, P);
						}
						else if (B->NoiseLayers.IsValidIndex(LocalSelectedLayer))
						{
							const FWorldGenNoiseLayer& L = B->NoiseLayers[LocalSelectedLayer];
							TArrayView<FWorldGenNoiseLayer const> Single(&L, 1);
							N01 = FWorldGenNoise::EvaluateLayers(Single, P);
						}

						// Biome height remap controls the actual terrain output range.
						// Apply it here so the inline preview matches what terrain generation uses.
						N01 = FMath::Lerp(B->HeightRemapMin, B->HeightRemapMax, N01);
					}

					// Map to a default blue -> white preview palette.
					N01 = FMath::Clamp(N01, 0.f, 1.f);
					if (!bDistributionMode && bDiscreteHeightMode)
					{
						const int32 qi = FMath::Clamp(FMath::RoundToInt(N01 * 255.f), 0, 255);
						N01 = static_cast<float>(qi) / 255.f;
					}
					FLinearColor BaseC = FMath::Lerp(
						FLinearColor(0.02f, 0.06f, 0.18f),
						FLinearColor(0.92f, 0.95f, 1.f),
						N01);

					if (bGridEdge)
					{
						BaseC = FMath::Lerp(BaseC, FLinearColor::Black, 0.65f);
					}
					Colors[I] = BaseC.ToFColorSRGB();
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

			if (!PreviewTexture || PreviewTexture->SizeX != Res || PreviewTexture->SizeY != Res || Colors.Num() != Res * Res)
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

			ENQUEUE_RENDER_COMMAND(WorldGenWriteBiomeNoiseEditorTexture)(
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

