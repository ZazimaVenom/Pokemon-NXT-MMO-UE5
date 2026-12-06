#requires -Version 5.1
# Offline fixtures for the actual packaging helpers. No engine or game is started.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$tools=Split-Path -Parent $PSScriptRoot
. (Join-Path $tools 'UnrealCommandLine.ps1')
. (Join-Path $tools 'WindowsGameBuild.ps1')
function Put([string]$File,[string]$Contents) {
 [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($File))
 [IO.File]::WriteAllText($File,$Contents)
}
function Confirm([bool]$Condition,[string]$Message) {
 if (!$Condition) { throw $Message }
}
function Reject([scriptblock]$Action,[string]$Reason) {
 $threw=$false
 try { & $Action | Out-Null } catch { if ($_.Exception.Message -notmatch $Reason) { throw };$threw=$true }
 Confirm $threw "Expected rejection for $Reason"
}
$dir=Join-Path ([IO.Path]::GetTempPath()) ("NXT windows fixture "+[Guid]::NewGuid().ToString('N'))
$previousLocal=$env:LOCALAPPDATA
try {
 $env:LOCALAPPDATA=Join-Path $dir 'Local App Data'
 $p=Join-Path $dir 'Unreal Projects/PokemonNXT/PokemonNXT.uproject'
 $config=Join-Path (Split-Path -Parent $p) 'Config/DefaultGame.ini'
 foreach ($section in @('UnrealEd','DeveloperToolSettings')) {
  $initial="[Unrelated]`r`nBuild=Never`r`n[/Script/$section.ProjectPackagingSettings]`r`nBuild=Never`r`n+MapsToCook=(FilePath=MainMenu)`r`nBuildTarget=UnrealGame`r`n[Next]`r`nBuildTarget=Other`r`n"
  Put $config $initial
  Set-NXTGamePackaging $p 'PokemonNXT'
  $one=[IO.File]::ReadAllText($config)
  Confirm ($one.Contains("[$('/Script/'+$section+'.ProjectPackagingSettings')]`r`nBuild=Always`r`nBuildTarget=PokemonNXT`r`n+MapsToCook") -and $one.Contains('[Unrelated]') -and $one.Contains('Build=Never') -and $one.Contains('BuildTarget=Other') -and !$one.Contains('UnrealGame')) 'Packaging setting replacement failed.'
  Set-NXTGamePackaging $p 'PokemonNXT'
  Confirm ([IO.File]::ReadAllText($config) -ceq $one) 'Configuration rerun modified the project.'
 }
 $backups=@(Get-ChildItem -LiteralPath (Split-Path -Parent $p) -Recurse -Filter 'DefaultGame.ini.bak' -File)
 Confirm ($backups.Count -eq 2) 'Expected two distinct backups.'
 $out=Join-Path $dir 'New Output'
 $logs=Join-Path $dir 'Logs'
 foreach ($cfg in @('Development','Shipping')) {
  $options=@(Get-NXTUATArguments $p $out 'PokemonNXT' $cfg)
  foreach ($item in @("-project=$p",'-target=PokemonNXT',"-clientconfig=$cfg",'-build','-cook','-stage','-package','-archive',"-archivedirectory=$out")) {
   Confirm ($item -cin $options) "Missing $item"
  }
  Confirm (!($options -match '^-skip|^-prebuilt|^-server|^-noclient')) 'Incorrect client flags.'
  $server=@(Get-NXTUATArguments $p $out 'PokemonNXT' $cfg -DedicatedServer)
  Confirm (('-server' -in $server) -and ("-serverconfig=$cfg" -in $server) -and !($server -match '^-target=')) 'Server target changed.'
  $archive=Join-Path $out $cfg
  $game=Join-Path $archive 'Windows/PokemonNXT'
  $name=if ($cfg -eq 'Development') {'PokemonNXT.exe'} else {'PokemonNXT-Win64-Shipping.exe'}
  $exe=Join-Path $game ("Binaries/Win64/"+$name)
  $stub=Join-Path $archive 'Windows/PokemonNXT.exe'
  Put $stub 'stub'
  Put (Join-Path $archive 'Windows/Engine/Binaries/Win64/CrashReportClient.exe') 'other'
  Reject {Get-NXTGamePackage $archive 'PokemonNXT' 'PokemonNXT' $cfg} 'Expected one cooked'
  Put $exe 'test fixture'
  Reject {Get-NXTGamePackage $archive 'PokemonNXT' 'PokemonNXT' $cfg} 'containers'
  Put (Join-Path $game 'Content/Paks/test.utoc') 'sample'
  $package=Get-NXTGamePackage $archive 'PokemonNXT' 'PokemonNXT' $cfg
  Confirm ($package.Executable -ceq $exe -and $package.Launcher -ceq $stub) 'Incorrect packaged executable.'
  # A real build uses Invoke-CheckedProcess. Simulate exit and token results here.
  function Invoke-CheckedProcess {
   param([string]$Executable,[string]$CommandLine,[string]$WorkingDirectory,[string]$LogStem,[int]$TimeoutMinutes)
   Confirm ($Executable -ceq $exe) 'Wrong target launched.'
   Confirm ($CommandLine -cmatch ' -NXTPackageProbe=([a-f0-9]{32})$') 'Unsafe or quoted token.'
   $token=($CommandLine -split '-NXTPackageProbe=')[-1]
   $location=if ($cfg -eq 'Shipping') { Join-Path $env:LOCALAPPDATA 'PokemonNXT' } else { $game }
   $marker=Join-Path $location ('Saved/PokemonNXTProbe/'+$token+'.ok')
   if ($scenario -eq 'ok') { Put $marker $token }
   elseif ($scenario -eq 'different') { Put $marker ('0'*32) }
   elseif ($scenario -eq 'failed') { throw 'Simulated failed launch' }
  }
  foreach ($scenario in @('missing','different','failed','ok')) {
   $action={Test-NXTGameStartup $package 'PokemonNXT' 'PokemonNXT' $logs}
   if ($scenario -eq 'ok') { & $action }
   elseif ($scenario -eq 'failed') { Reject $action 'Simulated failed launch' }
   else { Reject $action 'did not confirm' }
  }
 }
 Write-Host 'PASS - settings, backups, UAT command, packaged executable selection and startup evidence for Development and Shipping.'
} finally {
 $env:LOCALAPPDATA=$previousLocal
 if ([IO.Directory]::Exists($dir)) { [IO.Directory]::Delete($dir,$true) }
}
