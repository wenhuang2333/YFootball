using UnrealBuildTool;

public class YFootball2027Unreal : ModuleRules
{
	public YFootball2027Unreal(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		AddEngineThirdPartyPrivateStaticDependencies(Target, "FreeType2");

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"Slate",
			"SlateCore",
			"UMG",
			"Json",
			"JsonUtilities",
			"HTTP",
			"ImageWrapper",
			"ProceduralMeshComponent"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"RenderCore",
			"RHI"
		});

        bool WithStadiumSpeech = Target.Type != TargetType.Server &&
            (Target.Platform == UnrealTargetPlatform.Mac || Target.Platform == UnrealTargetPlatform.Win64 ||
             Target.Platform == UnrealTargetPlatform.IOS || Target.Platform == UnrealTargetPlatform.Android ||
             Target.Platform == UnrealTargetPlatform.Linux);
        if (WithStadiumSpeech) PrivateDependencyModuleNames.Add("TextToSpeech");
        PrivateDefinitions.Add("YF_STADIUM_SPEECH=" + (WithStadiumSpeech ? "1" : "0"));

		if (Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new string[] {"MeshDescription", "StaticMeshDescription"});

		PublicIncludePaths.AddRange(new string[] {
			"YFootball2027Unreal",
			"YFootball2027Unreal/Data",
			"YFootball2027Unreal/SimCore",
			"YFootball2027Unreal/Match3D",
			"YFootball2027Unreal/Facility3D",
			"YFootball2027Unreal/UI"
		});
	}
}
