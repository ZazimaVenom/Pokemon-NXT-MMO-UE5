#requires -Version 5.1
<#
.SYNOPSIS
Creates or resumes a UE5.8 project, validates/imports it, runs real multiplayer
smoke checks, and packages a Development client (optionally a dedicated server).
.DESCRIPTION
Requires installed Unreal Engine 5.8 and its Windows C++ toolchain. Every stage
must pass; failures stop the pipeline and retain logs. Does not download Unreal,
modify a firewall, launch a public server, or certify production capacity.
Not executed in the authoring environment, which has neither Unreal nor Windows.
#>
[CmdletBinding(DefaultParameterSetName='New')]
param(
    [Parameter(Mandatory=$true)][string]$EngineRoot,
    [Parameter(ParameterSetName='New')][string]$Destination="$PSScriptRoot\..\..\PokemonNXTGame",
    [Parameter(Mandatory=$true,ParameterSetName='Existing')][string]$Project,
    [string]$OutputRoot,
    [switch]$DedicatedServer,
    [ValidateRange(0,5000)][int]$RivalCount=0,
    [ValidateRange(1024,65535)][int]$TestPort=17777,
    [ValidateRange(1,1440)][int]$PackageTimeoutMinutes=240
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')

function Write-BuildJson([string]$Path, $Value) {
    [IO.File]::WriteAllText($Path, (ConvertTo-Json -InputObject $Value -Depth 10), (New-Object Text.UTF8Encoding $false))
}
function Quote-BuildArgument([string]$Value) {
    # ProcessStartInfo invokes PowerShell directly, never cmd.exe. A trailing
    # backslash must be doubled before the closing Windows argument quote.
    if ($Value -match '["\r\n]' -or $Value.IndexOf([char]0) -ge 0) { throw 'Build arguments cannot contain quotes, NUL or newlines.' }
    return '"' + [regex]::Replace($Value, '(\\+)$', '$1$1') + '"'
}
function Invoke-BuildStage([string]$Name,[string]$Script,[string[]]$Arguments,[int]$TimeoutMinutes) {
    $stage=[ordered]@{name=$Name; status='running'; startedUtc=[DateTime]::UtcNow.ToString('o'); script=$Script}
    $stages.Add($stage)
    Write-Host "[$Name] Starting. Logs: $runDirectory"
    $params=@('-NoLogo','-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',$Script)+$Arguments
    $commandLine=($params | ForEach-Object { Quote-BuildArgument $_ }) -join ' '
    try {
        Invoke-CheckedProcess -Executable $powerShell -CommandLine $commandLine -WorkingDirectory $runDirectory -LogStem (Join-Path $runDirectory $Name) -TimeoutMinutes $TimeoutMinutes
        $stage.status='passed'
    } catch { $stage.status='failed'; $stage['message']=$_.Exception.Message; throw }
    finally { $stage['finishedUtc']=[DateTime]::UtcNow.ToString('o') }
}

$runDirectory=$null
$projectPath=$null
$stages=New-Object 'System.Collections.Generic.List[object]'
$failure=$null
$artifacts=New-Object 'System.Collections.Generic.List[object]'
try {
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { throw 'BuildGame requires Windows and an installed UE5.8 C++ toolchain.' }
    $enginePath=(Resolve-Path -LiteralPath $EngineRoot).ProviderPath
    $powerShell=Join-Path $PSHOME 'powershell.exe'
    if (!(Test-Path -LiteralPath $powerShell)) { $powerShell=Join-Path $PSHOME 'pwsh.exe' }
    if (!(Test-Path -LiteralPath $powerShell)) { throw 'Cannot find this PowerShell installation executable.' }
    $versionPath=Join-Path $enginePath 'Engine\Build\Build.version'
    $version=Get-Content -LiteralPath $versionPath -Raw | ConvertFrom-Json
    if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 8) { throw 'Choose Unreal Engine 5.8.' }
    if ($PSCmdlet.ParameterSetName -eq 'Existing') {
        $projectPath=(Resolve-Path -LiteralPath $Project).ProviderPath
        if ([IO.Path]::GetExtension($projectPath) -ine '.uproject') { throw 'Project must be an existing .uproject file.' }
        $projectDirectory=Split-Path -Parent $projectPath
    } else {
        $projectDirectory=[IO.Path]::GetFullPath($Destination)
        $projectPath=Join-Path $projectDirectory 'PokemonNXTGame.uproject'
    }
    if ([string]::IsNullOrWhiteSpace($OutputRoot)) { $OutputRoot=Join-Path (Split-Path -Parent $projectDirectory) 'PokemonNXTBuilds' }
    $outputPath=[IO.Path]::GetFullPath($OutputRoot)
    $sourcePlugin=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
    foreach ($protectedRoot in @($projectDirectory,$sourcePlugin)) {
        $prefix=$protectedRoot.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
        if ($outputPath.Equals($protectedRoot,[StringComparison]::OrdinalIgnoreCase) -or $outputPath.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) {
            throw 'OutputRoot must be outside both the project and source plugin.'
        }
    }
    $runDirectory=Join-Path $outputPath ([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ')+'_'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $runDirectory | Out-Null
    Copy-Item -LiteralPath $versionPath -Destination (Join-Path $runDirectory 'Build.version')
    if ($PSCmdlet.ParameterSetName -eq 'New') {
        Invoke-BuildStage '01-create' (Join-Path $PSScriptRoot 'NewProject.ps1') @('-EngineRoot',$enginePath,'-Destination',$projectDirectory,'-CreateOnly') 30
    }
    # Existing projects deliberately use their installed plugin. Updating an
    # existing plugin is a separate file replacement, never a silent overwrite.
    $installedPlugin=Join-Path $projectDirectory 'Plugins\PokemonNXT'
    $installedTools=Join-Path $installedPlugin 'Tools'
    foreach ($scriptName in @('SetupProject.ps1','RunLiveAcceptance.ps1','PackageGame.ps1','WindowsGameBuild.ps1','EnsureGameTarget.ps1')) {
        if (!(Test-Path -LiteralPath (Join-Path $installedTools $scriptName) -PathType Leaf)) { throw "Installed plugin is incomplete or older than this pipeline: $scriptName. Merge both full source ZIPs into the project's Plugins/PokemonNXT folder first." }
    }
    Copy-Item -LiteralPath (Join-Path $installedPlugin 'PokemonNXT.uplugin') -Destination (Join-Path $runDirectory 'PokemonNXT.uplugin')
    Invoke-BuildStage '02-compile-test-import' (Join-Path $installedTools 'SetupProject.ps1') @('-EngineRoot',$enginePath,'-Project',$projectPath) 420
    Invoke-BuildStage '03-live-acceptance' (Join-Path $installedTools 'RunLiveAcceptance.ps1') @('-EngineRoot',$enginePath,'-Project',$projectPath,'-OutputRoot',(Join-Path $runDirectory 'Live'),'-Port',([string]$TestPort),'-RivalCount',([string]$RivalCount)) 20
    foreach ($kind in @('Client','Server')) {
        if ($kind -eq 'Server' -and !$DedicatedServer) { continue }
        $packageRoot=Join-Path $runDirectory $kind
        $arguments=@('-EngineRoot',$enginePath,'-Project',$projectPath,'-Output',$packageRoot)
        if ($kind -eq 'Server') { $arguments+='-DedicatedServer' }
        Invoke-BuildStage ('04-package-'+$kind.ToLowerInvariant()) (Join-Path $installedTools 'PackageGame.ps1') $arguments $PackageTimeoutMinutes
        $target=[IO.Path]::GetFileNameWithoutExtension($projectPath)
        if ($kind -eq 'Client') {
            . (Join-Path $installedTools 'EnsureGameTarget.ps1')
            $target=Ensure-NXTGameTarget -Project $projectPath
        }
        if ($kind -eq 'Server') { $target+='Server' }
        $executables=@(Get-ChildItem -LiteralPath $packageRoot -Recurse -File -Filter "$target.exe")
        $containers=@(Get-ChildItem -LiteralPath $packageRoot -Recurse -File | Where-Object { $_.Extension -in @('.pak','.utoc') })
        if ($executables.Count -eq 0 -or $containers.Count -eq 0) { throw "UAT returned success but no expected $kind executable/content container was found in $packageRoot." }
        $artifacts.Add([ordered]@{kind=$kind; directory=$packageRoot; executables=@($executables | ForEach-Object { [ordered]@{path=$_.FullName;sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()} }); contentContainers=$containers.Count})
    }
} catch { $failure=$_.Exception.Message }
finally {
    if ($runDirectory) {
        $status=if($failure){'failed'}else{'passed'}
        Write-BuildJson (Join-Path $runDirectory 'build-summary.json') ([ordered]@{
            schema=1; status=$status; project=$projectPath; completedUtc=[DateTime]::UtcNow.ToString('o')
            stages=$stages.ToArray(); artifacts=$artifacts.ToArray(); failure=$failure
            scope='Editor build, native automation, asset setup, three-process loopback smoke, Development packaging and packaged main-menu startup'
            notVerified=@('packaged executable gameplay','rendered UI and audio quality','public internet/DNS connectivity','full gameplay playthrough parity','100-player capacity','six-hour 5000-rival soak','adversarial security and real filesystem fault injection')
        })
    }
}
if ($failure) { [Console]::Error.WriteLine("FAIL: $failure"); if($runDirectory){Write-Host "Evidence: $runDirectory"}; exit 1 }
Write-Host "PASS: build, native tests, content setup, real three-process smoke, Development packaging and client menu startup completed. Output: $runDirectory"
Write-Host 'Packaged play, public network, visual/audio and capacity acceptance still require the remaining documented tests.'
exit 0
