// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "WorldGenBiomeDefinition.h"
#include "WorldGenBiomeDefinitionDetails.h"
#include "WorldGenTerrainSettingsDetails.h"
#include "WorldGenTerrainSettings.h"

class FWorldGenEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropertyModule.RegisterCustomClassLayout(
			UWorldGenTerrainSettings::StaticClass()->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FWorldGenTerrainSettingsDetails::MakeInstance));
		PropertyModule.RegisterCustomClassLayout(
			UWorldGenBiomeDefinition::StaticClass()->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FWorldGenBiomeDefinitionDetails::MakeInstance));
		PropertyModule.NotifyCustomizationModuleChanged();
	}

	virtual void ShutdownModule() override
	{
		if (FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
		{
			FPropertyEditorModule& PropertyModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
			PropertyModule.UnregisterCustomClassLayout(UWorldGenTerrainSettings::StaticClass()->GetFName());
			PropertyModule.UnregisterCustomClassLayout(UWorldGenBiomeDefinition::StaticClass()->GetFName());
		}
	}
};

IMPLEMENT_MODULE(FWorldGenEditorModule, world_genEditor);
