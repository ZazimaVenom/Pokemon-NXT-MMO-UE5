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
  if (Directory.Exists(Data))
   foreach (string File in Directory.GetFiles(Data,"*",SearchOption.AllDirectories))
    RuntimeDependencies.Add(File,StagedFileType.UFS);
 }
}
