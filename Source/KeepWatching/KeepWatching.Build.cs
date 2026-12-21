using UnrealBuildTool;

public class KeepWatching : ModuleRules
{
    public KeepWatching(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "AIModule", "InputCore", "Slate", "SlateCore", "UMG"
        });
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new[] {
                "UnrealEd", "UMGEditor"
            });
        }
    }
}
