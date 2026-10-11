// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class taptap : ModuleRules
{
	public taptap(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "ProceduralMeshComponent" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "Slate", "SlateCore", "ImageCore" });

		// 灰盒代码按功能分目录：Greybox/ 下全部是 2D 关卡灰盒
		PublicIncludePaths.Add(ModuleDirectory);
	}
}
