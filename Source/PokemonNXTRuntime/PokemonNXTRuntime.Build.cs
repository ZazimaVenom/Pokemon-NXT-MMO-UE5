using UnrealBuildTool;
using System.IO;
public class PokemonNXTRuntime : ModuleRules
{
 public PokemonNXTRuntime(ReadOnlyTargetRules Target) : base(Target)
 {
  PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
  bUseUnity = false;
  PublicDependencyModuleNames.AddRange(new[] {"Core","CoreUObject","Engine","DeveloperSettings","Json","UMG","SlateCore"});
  PrivateDependencyModuleNames.AddRange(new[] {"JsonUtilities","Projects","InputCore","Slate","PacketHandler","NetCore","Sockets","Networking","RenderCore","ImageCore","RHI","ApplicationCore","Synthesis"});
  AddEngineThirdPartyPrivateStaticDependencies(Target,"OpenSSL");
  string Data = Path.Combine(PluginDirectory,"Content","Data");
  // These files are read through the cooked UFS at startup. Never silently
  // produce a standalone game without the required data directory.
  if (Target.Type == TargetType.Game || Target.Type == TargetType.Client || Target.Type == TargetType.Server)
  {
   foreach (string Required in new[] {"world.json", "import_manifest.json", "battle_sprite_bounds.json"})
    if (!System.IO.File.Exists(Path.Combine(Data, Required)))
     throw new BuildException("Pokemon NXT runtime data missing: " + Path.Combine(Data, Required));
  }
  if (Directory.Exists(Data))
   foreach (string File in Directory.GetFiles(Data,"*",SearchOption.AllDirectories))
    RuntimeDependencies.Add(File,StagedFileType.UFS);
 }
}
