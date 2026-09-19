using UnrealBuildTool;
public class ULipSyncEditor : ModuleRules
{
    public ULipSyncEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ULipSync", "UnrealEd" });
        PrivateDependencyModuleNames.AddRange(new[] { "AssetTools", "AssetRegistry", "Slate", "SlateCore", "InputCore", "PropertyEditor", "DesktopPlatform", "Projects", "Sequencer", "MovieScene", "MovieSceneTracks", "LevelSequence", "AnimationDataController", "Json" });
    }
}
