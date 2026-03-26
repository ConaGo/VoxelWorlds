// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class world_genEditor : ModuleRules
{
	public world_genEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Slate",
			"SlateCore",
			"world_gen",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"PropertyEditor",
			"EditorStyle",
			"EditorWidgets",
			"ToolMenus",
			"RenderCore",
			"RHI",
		});
	}
}
