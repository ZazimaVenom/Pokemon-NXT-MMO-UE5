#requires -Version 5.1
[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][string]$EngineRoot,
 [Parameter(Mandatory=$true)][string]$Project,
 [string]$Output,
 [ValidateSet('Development','Shipping')][string]$Configuration='Development',
 [switch]$DedicatedServer,
 [ValidateRange(1,1440)][int]$TimeoutMinutes=300
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')
. (Join-Path $PSScriptRoot 'EnsureGameTarget.ps1')
. (Join-Path $PSScriptRoot 'WindowsGameBuild.ps1')
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { throw 'Packaging requires Windows and UE 5.8.' }
$p=(Resolve-Path -LiteralPath $Project).ProviderPath
$root=Split-Path -Parent $p
$projectName=[IO.Path]::GetFileNameWithoutExtension($p)
$EngineRoot=(Resolve-Path -LiteralPath $EngineRoot).ProviderPath
$version=Get-Content -Raw -LiteralPath (Join-Path $EngineRoot 'Engine\Build\Build.version') | ConvertFrom-Json
if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 8) { throw 'Select your UE 5.8 installation.' }
if (@(Get-Process -Name 'UnrealEditor','UnrealEditor-Cmd' -ErrorAction SilentlyContinue).Count) { throw 'Close Unreal Editor before packaging.' }
if (!(Test-Path -LiteralPath (Join-Path $root 'Plugins\PokemonNXT\PokemonNXT.uplugin') -PathType Leaf)) { throw 'Install PokemonNXT in the project Plugins folder first.' }
$runId=[DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss')+'-'+[Guid]::NewGuid().ToString('N').Substring(0,8)
if (!$Output) { $Output=Join-Path (Split-Path -Parent $root) ("PokemonNXTBuilds\Win64-$Configuration-$runId") }
$Output=[IO.Path]::GetFullPath($Output).TrimEnd('\','/')
if ($Output -ieq $root -or $Output.StartsWith(($root+[IO.Path]::DirectorySeparatorChar),[StringComparison]::OrdinalIgnoreCase)) {
 throw 'Use a fresh output directory outside the Unreal project.'
}
if ((Test-Path -LiteralPath $Output) -and @(Get-ChildItem -LiteralPath $Output -Force).Count) {
 throw "Output already contains files. Choose an empty folder. Previous packages were left untouched: $Output"
}
$mapSettings=@{MainMenuMap='/Game/PokemonNXT/Maps/MainMenu';OpenWorldMap='/Game/PokemonNXT/Maps/OpenWorld'}
$gameConfig=Join-Path $root 'Config\DefaultGame.ini'
if(Test-Path -LiteralPath $gameConfig) {
 $inSection=$false
 foreach($line in Get-Content -LiteralPath $gameConfig) {
  $trimmed=$line.Trim()
  if($trimmed -match '^\[(.+)\]$') { $inSection=($Matches[1] -eq '/Script/PokemonNXTRuntime.NXTSettings');continue }
  if($inSection -and $trimmed -match '^(MainMenuMap|OpenWorldMap)\s*=\s*(.*?)\s*$') { $mapSettings[$Matches[1]]=$Matches[2].Trim('"') }
 }
}
foreach ($map in $mapSettings.Values) {
 if($map -notmatch '^/([A-Za-z0-9_]+)/([A-Za-z0-9_/]+)$' -or $map.Contains('//')) { throw "Invalid map package setting: $map" }
 $mount=$Matches[1];$relative=$Matches[2]+'.umap'
 if($mount -eq 'Game') { $contentRoot=Join-Path $root 'Content' }
 elseif($mount -eq 'Engine') { $contentRoot=Join-Path $EngineRoot 'Engine\Content' }
 else {
  $descriptors=@(foreach($searchRoot in @((Join-Path $root 'Plugins'),(Join-Path $EngineRoot 'Engine\Plugins'))) {
   if(Test-Path -LiteralPath $searchRoot) { Get-ChildItem -LiteralPath $searchRoot -Filter "$mount.uplugin" -File -Recurse }
  })
  if($descriptors.Count -ne 1) { throw "Cannot resolve map content mount /$mount; ensure its plugin is installed without duplicates." }
  $contentRoot=Join-Path $descriptors[0].DirectoryName 'Content'
 }
 if (!(Test-Path -LiteralPath (Join-Path $contentRoot $relative))) { throw "Missing map $map. Open the editor and run Tools > Pokemon NXT > Import and Set Up before packaging." }
}

$gameTarget=Ensure-NXTGameTarget -Project $p -Configuration $Configuration
Set-NXTGamePackaging -Project $p -GameTarget $gameTarget
$logDir=Join-Path $root ("Saved\PokemonNXTWindows\$runId")
[void][IO.Directory]::CreateDirectory($logDir)
[void][IO.Directory]::CreateDirectory($Output)
$report=[ordered]@{status='FAIL';target=$gameTarget;configuration=$Configuration;project=$p;output=$Output;server=[bool]$DedicatedServer;menuVerified=$false}
try {
 Write-Host "New package: $Output"
 Write-Host "Packaging logs: $logDir"
 if (!$DedicatedServer) {
  $ubt=Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
  Write-Host "Compiling native Game target $gameTarget Win64 $Configuration"
  Invoke-NXTBuildBatch -Batch $ubt -Arguments @($gameTarget,'Win64',$Configuration,"-Project=$p",'-NoUBTMakefiles','-WaitMutex','-NoHotReloadFromIDE') -WorkingDirectory $root -LogStem (Join-Path $logDir 'GameBuild') -TimeoutMinutes $TimeoutMinutes
 }
 $uat=Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
 $uatArgs=Get-NXTUATArguments -Project $p -Output $Output -GameTarget $gameTarget -Configuration $Configuration -DedicatedServer:$DedicatedServer
 Write-Host 'Cooking, staging and archiving the new build...'
 Invoke-NXTBuildBatch -Batch $uat -Arguments $uatArgs -WorkingDirectory $root -LogStem (Join-Path $logDir 'Package') -TimeoutMinutes $TimeoutMinutes
 if (!$DedicatedServer) {
  $package=Get-NXTGamePackage -Output $Output -ProjectName $projectName -GameTarget $gameTarget -Configuration $Configuration
  $report['gameExecutable']=$package.Executable
  $report['launcher']=$package.Launcher
  $report['gameSha256']=(Get-FileHash -LiteralPath $package.Executable -Algorithm SHA256).Hash
  Test-NXTGameStartup -Package $package -ProjectName $projectName -GameTarget $gameTarget -LogDirectory $logDir
  $report.menuVerified=$true
  Write-Host "PASS: The newly compiled game loaded PokemonNXTRuntime, game data and the login screen."
  Write-Host "Launch the new game from: $($package.Launcher)"
  Write-Host "Keep the entire packaged folder together: $($package.PackageRoot)"
 }
 $report.status='PASS'
} catch {
 $report['error']=$_.Exception.Message
 throw
} finally {
 $result=Join-Path $logDir 'WindowsPackage.json'
 [IO.File]::WriteAllText($result,($report | ConvertTo-Json -Depth 5),(New-Object Text.UTF8Encoding $false))
 Write-Host "Package report: $result"
}
