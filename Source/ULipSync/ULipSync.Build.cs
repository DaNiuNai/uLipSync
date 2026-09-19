using UnrealBuildTool;

public class ULipSync : ModuleRules
{
    public ULipSync(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "MovieScene" });
        PrivateDependencyModuleNames.AddRange(new[] { "AudioCaptureCore", "AudioMixer", "Json" });
    }
}
