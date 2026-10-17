using UnrealBuildTool;
public class RoomHoldResetEditor : ModuleRules
{
    public RoomHoldResetEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "RoomHoldReset", "UnrealEd", "AssetTools",
            "AssetRegistry", "ToolMenus", "Slate", "SlateCore", "UMG", "InputCore", "BlueprintGraph", "KismetCompiler", "RHI", "RenderCore"
        });
    }
}
