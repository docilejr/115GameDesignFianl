using UnrealBuildTool;

public class KeepWatchingTarget : TargetRules
{
    public KeepWatchingTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("KeepWatching");
    }
}
