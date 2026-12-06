using UnrealBuildTool;
public class PokemonNXTEditor : ModuleRules
{
 public PokemonNXTEditor(ReadOnlyTargetRules Target) : base(Target)
 {
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
  PrivateDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","PokemonNXTRuntime","UnrealEd","AssetTools","AssetRegistry","ToolMenus","LevelEditor","Slate","SlateCore","Projects","Json","JsonUtilities","MaterialEditor","EngineSettings","DeveloperSettings","DeveloperToolSettings","RenderCore","RHI"});
 }
}
