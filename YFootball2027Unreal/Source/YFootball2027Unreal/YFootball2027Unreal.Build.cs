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
            "ImageCore",
			"ProceduralMeshComponent"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"AssetRegistry",
			"RenderCore",
			"RHI"
		});

        // Stage once for a shipped client. The editor reads the original library.
        if (Target.Type == TargetType.Game || Target.Type == TargetType.Client)
        {
            string Project = System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory, "../.."));
            string Index = System.IO.Path.Combine(Project, "Content/Data/card_art.tsv");
            ExternalDependencies.Add(Index);
            foreach (string Row in System.IO.File.ReadLines(Index))
            {
                string[] Fields = Row.Split('\t');
                string Source = System.IO.Path.GetFullPath(System.IO.Path.Combine(Project, "../card", Fields[2]));
                RuntimeDependencies.Add("$(ProjectDir)/Content/CardArt/" + Fields[0] + System.IO.Path.GetExtension(Source),
                    Source, StagedFileType.UFS);
            }
        }

        bool WithStadiumSpeech = Target.Type != TargetType.Server &&
            (Target.Platform == UnrealTargetPlatform.Mac || Target.Platform == UnrealTargetPlatform.Win64 ||
             Target.Platform == UnrealTargetPlatform.IOS || Target.Platform == UnrealTargetPlatform.Android ||
             Target.Platform == UnrealTargetPlatform.Linux);
        if (Target.Platform == UnrealTargetPlatform.Mac) PublicFrameworks.Add("AVFAudio");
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
