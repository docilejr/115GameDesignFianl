using UnrealBuildTool;

public class KeepWatchingEditorTarget : TargetRules
{
    public KeepWatchingEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("KeepWatching");
    }
}
