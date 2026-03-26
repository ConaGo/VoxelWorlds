// Copyright Epic Games, Inc. All Rights Reserved.

#include "WorldGenTerrainSettingsDetails.h"

#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Async/Async.h"
#include "Engine/Texture2DDynamic.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "Styling/AppStyle.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "SWorldGenTerrainPreviewViewport.h"
#include "WorldGenTerrainGenerator.h"
#include "WorldGenTerrainSettings.h"
#include "WorldGenTypes.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Widgets/Layout/SSplitter.h"

namespace
{
	class FWorldGenTerrainSettingsDefaultDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance()
		{
			return MakeShareable(new FWorldGenTerrainSettingsDefaultDetails);
		}

		void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			// Default property layout; nested IDetailsView uses this to avoid split layout recursion.
		}
	};
}

#define LOCTEXT_NAMESPACE "WorldGenTerrainSettingsDetails"

TSharedRef<IDetailCustomization> FWorldGenTerrainSettingsDetails::MakeInstance()
{
	return MakeShareable(new FWorldGenTerrainSettingsDetails());
}

void FWorldGenTerrainSettingsDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	if (Objects.Num() == 0 || !Objects[0].IsValid())
	{
		return;
	}

	SettingsWeak = Cast<UWorldGenTerrainSettings>(Objects[0].Get());
	if (!SettingsWeak.IsValid())
	{
		return;
	}
	BasePreviewCenter = (SettingsWeak->WorldMin + SettingsWeak->WorldMax) * 0.5f;
	BasePreviewHalfExtent = (SettingsWeak->WorldMax - SettingsWeak->WorldMin) * 0.5f;

	// Outer panel: only the split row; all editable properties live in the nested details view on the right.
	DetailBuilder.HideCategory(FName("World"));
	DetailBuilder.HideCategory(FName("World|Distribution"));
	DetailBuilder.HideCategory(FName("World|Sea"));
	DetailBuilder.HideCategory(FName("World|Rivers"));
	DetailBuilder.HideCategory(FName("Biomes"));
	DetailBuilder.HideCategory(FName("Biomes|Embedded"));
	DetailBuilder.HideCategory(FName("Terrain Preview"));
	DetailBuilder.HideCategory(FName("Terrain Preview|Height"));

	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	if (!NestedTerrainSettingsDetails.IsValid())
	{
		FDetailsViewArgs DetailsArgs;
		DetailsArgs.bUpdatesFromSelection = false;
		DetailsArgs.bLockable = false;
		DetailsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
		DetailsArgs.bAllowSearch = true;
		DetailsArgs.bShowScrollBar = true;
		NestedTerrainSettingsDetails = PropertyEditor.CreateDetailView(DetailsArgs);
		NestedTerrainSettingsDetails->RegisterInstancedCustomPropertyLayout(
			UWorldGenTerrainSettings::StaticClass(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FWorldGenTerrainSettingsDefaultDetails::MakeInstance));
	}
	NestedTerrainSettingsDetails->SetObject(SettingsWeak.Get());

	IDetailCategoryBuilder& SplitCat = DetailBuilder.EditCategory(
		"WorldGenSplitLayout",
		LOCTEXT("WorldGenSplitLayout", "Terrain"),
		ECategoryPriority::Important);
	SplitCat.SetSortOrder(-10000);

	SplitCat.AddCustomRow(LOCTEXT("PreviewSplitRow", "Preview"))
		.WholeRowContent()
		.MinDesiredWidth(700.f)
		[
			SNew(SBox)
			.MinDesiredHeight(420.f)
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
					  .Padding(0, 0, 0, 4)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						  .AutoWidth()
						  .VAlign(VAlign_Center)
						  .Padding(0, 0, 6, 0)
						[
							SNew(SCheckBox)
							.ToolTipText(LOCTEXT("VoxelizedToggleTip", "Show discrete voxels (snap to voxel grid) vs high-res continuous image."))
							.IsChecked_Lambda([this]() -> ECheckBoxState
							{
								if (const UWorldGenTerrainSettings* Settings = SettingsWeak.Get())
								{
									return Settings->bPreviewVoxelized ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
								}
								return ECheckBoxState::Checked;
							})
							.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
							{
								if (UWorldGenTerrainSettings* Settings = SettingsWeak.Get())
								{
									Settings->Modify();
									Settings->bPreviewVoxelized = (State == ECheckBoxState::Checked);
									RefreshPreview();
								}
							})
							[
								SNew(STextBlock)
								.Text(LOCTEXT("VoxelizedToggleLabel", "Voxelized"))
							]
						]
					]
					+ SVerticalBox::Slot()
					  .AutoHeight()
					  .Padding(0, 0, 0, 6)
					[
						SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 10, 0)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("PreviewVoxelSliderLabel", "Voxel size (vs map)"))
					.ToolTipText(LOCTEXT("PreviewVoxelSliderTip", "Edge length of one preview voxel as a fraction of the shorter world axis (WorldMax - WorldMin). Height and biome previews sample a discrete grid; smaller values = finer voxels."))
				]
				+ SHorizontalBox::Slot()
				  .FillWidth(1.f)
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 10, 0)
				[
					SNew(SSlider)
					.Value_Lambda([this]() -> float
					{
						static constexpr float RelMin = 0.0001f;
						static constexpr float RelMax = 0.5f;
						if (const UWorldGenTerrainSettings* Settings = SettingsWeak.Get())
						{
							const float V = FMath::Clamp(Settings->PreviewVoxelSizeRelativeToMap, RelMin, RelMax);
							return (V - RelMin) / (RelMax - RelMin);
						}
						return (0.001f - RelMin) / (RelMax - RelMin);
					})
					.OnValueChanged_Lambda([this](float Slider01)
					{
						static constexpr float RelMin = 0.0001f;
						static constexpr float RelMax = 0.5f;
						if (UWorldGenTerrainSettings* Settings = SettingsWeak.Get())
						{
							Settings->Modify();
							const float T = FMath::Clamp(Slider01, 0.f, 1.f);
							Settings->PreviewVoxelSizeRelativeToMap = FMath::Lerp(RelMin, RelMax, T);
							RefreshPreview();
						}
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
						if (const UWorldGenTerrainSettings* Settings = SettingsWeak.Get())
						{
							const float Pct = Settings->PreviewVoxelSizeRelativeToMap * 100.f;
							return FText::FromString(FString::Printf(TEXT("%.3g%%"), Pct));
						}
						return FText::GetEmpty();
					})
				]
			]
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
					SNew(SButton)
					.Text(LOCTEXT("RefreshPreview", "Refresh Preview"))
					.OnClicked_Lambda([this]() -> FReply
					{
						RefreshPreview();
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(8, 0, 4, 0)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ViewLabel", "View"))
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 4, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("ViewHeightBtn", "Height"))
					.ToolTipText(LOCTEXT("ViewHeightTip", "Discrete voxel-column heights on the preview grid (quantized world sampling), color ramp + contours."))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (SettingsWeak.IsValid())
						{
							SettingsWeak->Modify();
							SettingsWeak->PreviewMode = EWorldGenTerrainPreviewMode::HeightRamp;
							RefreshPreview();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .VAlign(VAlign_Center)
				  .Padding(0, 0, 12, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("ViewBiomeBtn", "Biomes"))
					.ToolTipText(LOCTEXT("ViewBiomeTip", "Dominant biome per preview voxel column (same discrete grid as height; no sub-voxel noise in the image)."))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (SettingsWeak.IsValid())
						{
							SettingsWeak->Modify();
							SettingsWeak->PreviewMode = EWorldGenTerrainPreviewMode::BiomeDistribution;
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
					SNew(STextBlock)
					.Text(LOCTEXT("ResLabel", "Resolution"))
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				[
					SNew(STextBlock)
					.Text_Lambda([this]() -> FText
					{
						const int32 R = GetDynamicPreviewResolution();
						return FText::FromString(FString::Printf(TEXT("%d x %d"), R, R));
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
				  .Padding(0, 0, 6, 0)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ZoomNavLabel", "Zoom / pan"))
					.Font(IDetailLayoutBuilder::GetDetailFont())
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .Padding(0, 0, 4, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("ZoomOutBtn", "−"))
					.ToolTipText(LOCTEXT("ZoomOutTip", "Zoom out"))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (PreviewViewport.IsValid())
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
					.Text(LOCTEXT("ZoomResetBtn", "Center"))
					.ToolTipText(LOCTEXT("ZoomResetTip", "Reset zoom and pan to default"))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (PreviewViewport.IsValid())
						{
							PreviewViewport->ResetView();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .Padding(6, 0, 2, 0)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ScalePresetLabel", "Scale"))
					.Font(IDetailLayoutBuilder::GetDetailFont())
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .Padding(0, 0, 2, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("ScaleMacroBtn", "Macro"))
					.ToolTipText(LOCTEXT("ScaleMacroTip", "Large world overview"))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (PreviewViewport.IsValid())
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
					.Text(LOCTEXT("ScaleMesoBtn", "Meso"))
					.ToolTipText(LOCTEXT("ScaleMesoTip", "Regional detail"))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (PreviewViewport.IsValid())
						{
							PreviewViewport->SetView(1.5f);
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .Padding(0, 0, 8, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("ScaleMicroBtn", "Micro"))
					.ToolTipText(LOCTEXT("ScaleMicroTip", "Fine local detail"))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (PreviewViewport.IsValid())
						{
							PreviewViewport->SetView(6.f);
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				  .AutoWidth()
				  .Padding(0, 0, 8, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("ZoomInBtn", "+"))
					.ToolTipText(LOCTEXT("ZoomInTip", "Zoom in"))
					.OnClicked_Lambda([this]() -> FReply
					{
						if (PreviewViewport.IsValid())
						{
							PreviewViewport->ZoomIn();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				  .FillWidth(1.f)
				  .VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ZoomPanHint", "Scroll wheel or trackpad pinch to zoom. Drag to pan."))
					.Font(IDetailLayoutBuilder::GetDetailFont())
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.AutoWrapText(true)
				]
			]
			+ SVerticalBox::Slot()
			  .AutoHeight()
			  .Padding(0, 4)
			[
				SAssignNew(PreviewSquareBox, SBox)
				.HeightOverride_Lambda([this]() -> FOptionalSize
				{
					if (PreviewSquareBox.IsValid())
					{
						const FVector2D Size = PreviewSquareBox->GetCachedGeometry().GetLocalSize();
						if (Size.X > 8.f)
						{
							return FOptionalSize(Size.X);
						}
					}
					return FOptionalSize(512.f);
				})
				[
					SAssignNew(PreviewViewport, SWorldGenTerrainPreviewViewport)
					.ViewportSize(512.f)
					.OnViewChanged(FSimpleDelegate::CreateSP(this, &FWorldGenTerrainSettingsDetails::OnPreviewViewChanged))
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
					]
				]
				+ SSplitter::Slot()
				.Value(0.58f)
				[
					SNew(SBox)
					.MinDesiredWidth(320.f)
					[
						NestedTerrainSettingsDetails.ToSharedRef()
					]
				]
			]
		];

	RefreshPreview();
}

void FWorldGenTerrainSettingsDetails::OnPreviewViewChanged()
{
	RefreshPreview();
}

int32 FWorldGenTerrainSettingsDetails::GetDynamicPreviewResolution() const
{
	float BaseSize = 512.f;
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

	// Voxel mode: prevent oversampling beyond visible voxel columns; keeps preview discrete/crisp.
	if (const UWorldGenTerrainSettings* Settings = SettingsWeak.Get())
	{
		if (Settings->bPreviewVoxelized)
		{
			const float UnitsPerVoxel = FMath::Max(Settings->GetPreviewQuantizeWorldStep(), 0.0001f);
			const FBox2D Bounds = BuildCurrentPreviewBounds(Settings);
			const FVector2D Span = Bounds.Max - Bounds.Min;
			const float VisibleWorldExtent = FMath::Max(1.f, FMath::Min(Span.X, Span.Y));
			const int32 VisibleVoxelColumns = FMath::Clamp(FMath::RoundToInt(VisibleWorldExtent / UnitsPerVoxel), 1, 2048);
			Resolution = FMath::Min(Resolution, VisibleVoxelColumns);
		}
	}

	return Resolution;
}

FBox2D FWorldGenTerrainSettingsDetails::BuildCurrentPreviewBounds(UWorldGenTerrainSettings const* Settings) const
{
	if (!Settings)
	{
		return FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
	}

	const FVector2D Center = (Settings->WorldMin + Settings->WorldMax) * 0.5f;
	const FVector2D Half = (Settings->WorldMax - Settings->WorldMin) * 0.5f;
	FVector2D UseCenter = Center;
	FVector2D UseHalf = Half;

	if (PreviewViewport.IsValid())
	{
		const float Zoom = FMath::Max(PreviewViewport->GetZoom(), 0.125f);
		UseHalf = Half / Zoom;

		const float ViewportSize = FMath::Max(PreviewViewport->GetViewportSize(), 1.f);
		const FVector2D PanPx = PreviewViewport->GetPanPixels();
		const FVector2D Pan01(PanPx.X / ViewportSize, PanPx.Y / ViewportSize);
		const FVector2D PanWorld(Pan01.X * UseHalf.X * 2.f, Pan01.Y * UseHalf.Y * 2.f);

		// Drag should move the viewed world region naturally (grab-and-move behavior).
		UseCenter = Center - PanWorld;
		UseCenter.X = FMath::Clamp(UseCenter.X, Settings->WorldMin.X + UseHalf.X, Settings->WorldMax.X - UseHalf.X);
		UseCenter.Y = FMath::Clamp(UseCenter.Y, Settings->WorldMin.Y + UseHalf.Y, Settings->WorldMax.Y - UseHalf.Y);
	}

	return FBox2D(UseCenter - UseHalf, UseCenter + UseHalf);
}

void FWorldGenTerrainSettingsDetails::RefreshPreview()
{
	UWorldGenTerrainSettings* Settings = SettingsWeak.Get();
	if (!Settings || !PreviewImage.IsValid())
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
			FName(TEXT("WorldGenTerrainPreviewBrush"))));
		CachedBrushResolution = Res;
	}

	PreviewImage->Invalidate(EInvalidateWidgetReason::Layout);

	const FBox2D Bounds = BuildCurrentPreviewBounds(Settings);
	const float QuantizeStep = Settings->bPreviewVoxelized ? Settings->GetPreviewQuantizeWorldStep() : 0.f;
	const uint64 ThisRevision = RequestedPreviewRevision;
	bPreviewBuildInFlight = true;
	bPreviewRefreshQueued = false;
	InFlightPreviewRevision = ThisRevision;

	TWeakObjectPtr<UWorldGenTerrainSettings> SettingsForTask = Settings;
	Async(EAsyncExecution::ThreadPool, [this, SettingsForTask, Res, Bounds, QuantizeStep, ThisRevision]()
	{
		TArray<FWorldGenTerrainSample> Samples;
		TArray<FColor> Colors;
		TArray64<uint8> RawData;
		if (UWorldGenTerrainSettings* TaskSettings = SettingsForTask.Get())
		{
			FWorldGenTerrainGenerator::GenerateGrid(
				TaskSettings,
				FIntPoint(Res, Res),
				Bounds,
				Samples,
				QuantizeStep);
			FWorldGenTerrainGenerator::BuildPreviewColors(Samples, FIntPoint(Res, Res), TaskSettings, Colors);
			if (Colors.Num() == Res * Res)
			{
				const int64 ByteCount = static_cast<int64>(Res) * static_cast<int64>(Res) * static_cast<int64>(sizeof(FColor));
				RawData.SetNum(ByteCount);
				FMemory::Memcpy(RawData.GetData(), Colors.GetData(), static_cast<SIZE_T>(ByteCount));
			}
		}

		AsyncTask(ENamedThreads::GameThread, [this, Res, ThisRevision, RawData = MoveTemp(RawData)]() mutable
		{
			bPreviewBuildInFlight = false;
			const bool bOutdated = (ThisRevision != RequestedPreviewRevision);
			if (bOutdated || bPreviewRefreshQueued)
			{
				bPreviewRefreshQueued = false;
				RefreshPreview();
				return;
			}

			if (!PreviewTexture || PreviewTexture->SizeX != Res || PreviewTexture->SizeY != Res || RawData.Num() == 0)
			{
				return;
			}

			FTexture2DDynamicResource* TextureResource = static_cast<FTexture2DDynamicResource*>(PreviewTexture->GetResource());
			if (!TextureResource)
			{
				return;
			}

			ENQUEUE_RENDER_COMMAND(WorldGenWritePreviewTexture)(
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
