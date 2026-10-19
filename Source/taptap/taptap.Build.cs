// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class taptap : ModuleRules
{
	public taptap(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 不用合并编译：各文件匿名命名空间里有同名的小工具（GLoaded、Hex……），合并后会重定义；模块文件不多，单独编译也不慢
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "ProceduralMeshComponent" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "Slate", "SlateCore", "ImageCore", "EngineSettings", "RoomHoldReset", "Niagara" }); // RoomHoldReset：3D 房间的进度存档和进出关卡（决策 F11）；Niagara：组员做的粒子特效（决策 V1）

		// 灰盒代码按功能分目录：Greybox/ 下全部是 2D 关卡灰盒
		PublicIncludePaths.Add(ModuleDirectory);
	}
}
