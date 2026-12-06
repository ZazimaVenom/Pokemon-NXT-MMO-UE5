<# Builds, runs the native tests, imports bundled content and verifies the generated
   maps in Unreal. Existing imported assets/maps are retained. No success is claimed
   unless the current invocation produces a fresh passing engine report. #>
[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][string]$EngineRoot,
 [Parameter(Mandatory=$true)][string]$Project,
 [switch]$OpenEditor,
 [ValidateRange(1,1440)][int]$SetupTimeoutMinutes=240
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')
$enginePath=(Resolve-Path -LiteralPath $EngineRoot).ProviderPath
$projectPath=(Resolve-Path -LiteralPath $Project).ProviderPath
$projectDirectory=Split-Path -Parent $projectPath
$editorCmd=Join-Path $enginePath 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$editor=Join-Path $enginePath 'Engine\Binaries\Win64\UnrealEditor.exe'
if([IO.Path]::GetExtension($projectPath) -ine '.uproject') { throw 'Project must identify an existing .uproject file.' }
foreach($requiredFile in @($editorCmd,$editor)) { if(!(Test-Path -LiteralPath $requiredFile -PathType Leaf)) { throw "Required Unreal executable is missing: $requiredFile" } }
$pluginManifest=Join-Path $projectDirectory 'Plugins\PokemonNXT\Content\Data\import_manifest.json'
if(!(Test-Path -LiteralPath $pluginManifest)) { throw 'Install the complete PokemonNXT plugin in the project Plugins folder first.' }

. (Join-Path $PSScriptRoot 'EnsureGameTarget.ps1')
. (Join-Path $PSScriptRoot 'WindowsGameBuild.ps1')
if (@(Get-Process -Name 'UnrealEditor','UnrealEditor-Cmd' -ErrorAction SilentlyContinue).Count) { throw 'Close Unreal Editor before preparing the game project.' }
$gameTarget=Ensure-NXTGameTarget -Project $projectPath

# This builds UHT/C++ and demands all real native Automation tests before import.
& (Join-Path $PSScriptRoot 'ValidateUnreal.ps1') -EngineRoot $enginePath -Project $projectPath
if($LASTEXITCODE -ne 0) { throw 'Native Unreal validation did not succeed; setup stopped.' }
$runName=[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ')+'_'+[Guid]::NewGuid().ToString('N')
$runDirectory=Join-Path $projectDirectory "Saved\PokemonNXTSetup\$runName"
New-Item -ItemType Directory -Path $runDirectory | Out-Null
$reportPath=Join-Path $runDirectory 'setup.json'
$logPath=Join-Path $runDirectory 'UnrealSetup.log'
Write-Host 'Importing all bundled content and generating game levels. The first import can take considerable time.'
$setupArguments=@($projectPath,'-run=NXTSetup','-unattended','-nop4','-NoSplash','-NoSound','-AllowCommandletRendering','-stdout','-FullStdOutLogOutput',"-Report=$reportPath","-AbsLog=$logPath")
$setupCommand=ConvertTo-UnrealCommandLine $setupArguments
Invoke-CheckedProcess -Executable $editorCmd -CommandLine $setupCommand -WorkingDirectory $projectDirectory -LogStem (Join-Path $runDirectory 'Setup') -TimeoutMinutes $SetupTimeoutMinutes
if(!(Test-Path -LiteralPath $reportPath -PathType Leaf)) { throw "Unreal did not produce a fresh setup report: $reportPath" }
$report=Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 | ConvertFrom-Json
$manifest=Get-Content -LiteralPath $pluginManifest -Raw -Encoding UTF8 | ConvertFrom-Json
$expectedPackages=@($manifest.assets | Where-Object { $_.PSObject.Properties['package'] -and $_.package }).Count
$expectedTextures=@($manifest.assets | Where-Object { $_.source -like '*.png' -and $_.PSObject.Properties['package'] -and $_.package }).Count
if($report.status -cne 'PASS' -or $report.setup_completed -ne $true -or $report.content_verified -ne $true -or $expectedTextures -le 0 -or $report.color_textures_verified -ne $true -or $report.verified_color_textures -ne $expectedTextures -or
        $report.native_materials_verified -ne $true -or $report.material_shaders_verified -ne $true -or $report.map_render_assets_verified -ne $true -or $report.imported_packages -ne $expectedPackages -or $report.map_actors -ne $manifest.maps.Count) {
 throw "Generated game content did not pass verification. Inspect $reportPath"
}
Set-NXTGamePackaging -Project $projectPath -GameTarget $gameTarget
Write-Host "PASS: native tests passed and Unreal verified $expectedPackages imported packages, including $expectedTextures color textures, material graphs/shaders and $($manifest.maps.Count) maps with render assets."
Write-Host "Evidence: $reportPath"
Write-Host 'Rendering, actual multiplayer play and capacity acceptance still require the checks in Docs/ACCEPTANCE_TESTS.md.'
# A new editor process picks up repaired world assets and project configuration.
if($OpenEditor) { & $editor $projectPath }
