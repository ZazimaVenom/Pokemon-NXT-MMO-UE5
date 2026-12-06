param([Parameter(Mandatory=$true)][string]$EngineRoot,[string]$Destination="$PSScriptRoot\..\..\PokemonNXTGame",[switch]$CreateOnly)
$ErrorActionPreference='Stop'
$engine=Resolve-Path $EngineRoot
$version=Join-Path $engine 'Engine\Build\Build.version'
if (!(Test-Path $version)) { throw 'EngineRoot must be the Unreal Engine installation folder.' }
$v=Get-Content $version -Raw | ConvertFrom-Json
if ($v.MajorVersion -ne 5 -or $v.MinorVersion -ne 8) { throw 'This source targets Unreal Engine 5.8. Select that installation.' }
$dest=[IO.Path]::GetFullPath($Destination)
if ((Test-Path $dest) -and (Get-ChildItem $dest -Force | Select-Object -First 1)) { throw 'Destination is not empty. Choose an empty destination.' }
$pluginRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
if ($dest.StartsWith($pluginRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) { throw 'Choose a destination outside the plugin folder.' }
New-Item -ItemType Directory -Force -Path "$dest\Plugins","$dest\Source\PokemonNXTGame","$dest\Config" | Out-Null
Copy-Item (Join-Path $PSScriptRoot '..') "$dest\Plugins\PokemonNXT" -Recurse -Force
@'
{"FileVersion":3,"EngineAssociation":"5.8","Modules":[{"Name":"PokemonNXTGame","Type":"Runtime","LoadingPhase":"Default"}],"Plugins":[{"Name":"PokemonNXT","Enabled":true}]}
'@ | Set-Content "$dest\PokemonNXTGame.uproject" -Encoding UTF8
@'
using UnrealBuildTool;
public class PokemonNXTGame : ModuleRules { public PokemonNXTGame(ReadOnlyTargetRules Target):base(Target) { PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs; PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","PokemonNXTRuntime"}); } }
'@ | Set-Content "$dest\Source\PokemonNXTGame\PokemonNXTGame.Build.cs" -Encoding UTF8
@'
#include "Modules/ModuleManager.h"
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, PokemonNXTGame, "PokemonNXTGame");
'@ | Set-Content "$dest\Source\PokemonNXTGame\PokemonNXTGame.cpp" -Encoding UTF8
foreach ($kind in @('Game','Editor','Server')) {
 $suffix=if ($kind -eq 'Game') {''} else {$kind}
 $name="PokemonNXTGame$suffix"
 $body="using UnrealBuildTool;`npublic class ${name}Target : TargetRules { public ${name}Target(TargetInfo Target):base(Target) { Type=TargetType.$kind; DefaultBuildSettings=BuildSettingsVersion.Latest; IncludeOrderVersion=EngineIncludeOrderVersion.Latest; ExtraModuleNames.Add(`"PokemonNXTGame`"); } }"
 $body | Set-Content "$dest\Source\$name.Target.cs" -Encoding UTF8
}
$project=Join-Path $dest 'PokemonNXTGame.uproject'
if ($CreateOnly) { Write-Host "Created $project. Build/import have not run."; return }
& (Join-Path $PSScriptRoot 'SetupProject.ps1') -EngineRoot $engine -Project $project -OpenEditor
