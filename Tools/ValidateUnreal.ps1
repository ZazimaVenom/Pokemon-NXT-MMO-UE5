#requires -Version 5.1
<#
.SYNOPSIS
Build an existing UE 5.8 Editor target and require actual PokemonNXT Automation results.
.DESCRIPTION
Does not import assets, edit project settings, cook, or package. Run against a test
project with this plugin installed and enabled. This script has NOT been executed
in the authoring workspace, which has neither Unreal Engine nor PowerShell.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$EngineRoot,
    [Parameter(Mandatory=$true)][string]$Project,
    [string]$EditorTarget,
    [string]$OutputRoot,
    [ValidateRange(1,720)][int]$BuildTimeoutMinutes = 120,
    [ValidateRange(1,720)][int]$TestTimeoutMinutes = 30
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')

function Get-RequiredProperty($Object, [string]$Name) {
    if ($null -eq $Object) { throw "Report contains a null object; required property: $Name" }
    $property = $Object.PSObject.Properties[$Name]
    if ($null -eq $property -or $null -eq $property.Value) {
        throw "Automation report is missing required property '$Name'."
    }
    return $property.Value
}

function Get-ReportCount($Object, [string]$Name) {
    $value = Get-RequiredProperty $Object $Name
    if ($value -is [string] -or $value -is [bool] -or [string]$value -notmatch '^\d+$') {
        throw "Automation report has an invalid count '$Name'."
    }
    return [long]$value
}

try {
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { throw 'This validation script requires Windows and a Win64 UE 5.8 toolchain.' }
    $enginePath = (Resolve-Path -LiteralPath $EngineRoot).ProviderPath
    $projectPath = (Resolve-Path -LiteralPath $Project).ProviderPath
    if ([IO.Path]::GetExtension($projectPath) -ine '.uproject') { throw 'Project must identify an existing .uproject file.' }
    $projectDirectory = Split-Path -Parent $projectPath
    $buildScript = Join-Path $enginePath 'Engine\Build\BatchFiles\Build.bat'
    $editor = Join-Path $enginePath 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $versionPath = Join-Path $enginePath 'Engine\Build\Build.version'
    foreach ($requiredFile in @($buildScript, $editor, $versionPath)) {
        if (-not (Test-Path -LiteralPath $requiredFile -PathType Leaf)) { throw "Required engine file is missing: $requiredFile" }
    }
    $version = Get-Content -LiteralPath $versionPath -Raw | ConvertFrom-Json
    if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 8) { throw 'Select an Unreal Engine 5.8 installation.' }
    if ([string]::IsNullOrWhiteSpace($EditorTarget)) {
        $editorFiles=@(Get-ChildItem -LiteralPath (Join-Path $projectDirectory 'Source') -Recurse -File -Filter '*.Target.cs' |
            Where-Object { [IO.File]::ReadAllText($_.FullName) -match '\bType\s*=\s*(?:UnrealBuildTool\s*\.\s*)?TargetType\s*\.\s*Editor\b' })
        if ($editorFiles.Count -ne 1) { throw 'Expected one project Editor target. Use -EditorTarget to select it.' }
        $EditorTarget=$editorFiles[0].Name -replace '\.Target\.cs$',''
    }
    if ($EditorTarget -notmatch '^[A-Za-z_][A-Za-z0-9_]*$') { throw 'EditorTarget must be a C++ target name, without a path or .Target.cs extension.' }
    if ([string]::IsNullOrWhiteSpace($OutputRoot)) { $OutputRoot = Join-Path $projectDirectory 'Saved\Automation\PokemonNXT' }
    $runName = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ') + '_' + [Guid]::NewGuid().ToString('N')
    $runDirectory = Join-Path ([IO.Path]::GetFullPath($OutputRoot)) $runName
    $reportDirectory = Join-Path $runDirectory 'Report'
    New-Item -ItemType Directory -Path $reportDirectory -Force | Out-Null
    Copy-Item -LiteralPath $versionPath -Destination (Join-Path $runDirectory 'Build.version')

    # Build.bat requires cmd.exe. Refuse expansion/control characters instead of
    # trying to escape arbitrary shell syntax. Ordinary paths containing spaces work.
    $buildArguments = @($buildScript, $EditorTarget, 'Win64', 'Development', "-Project=$projectPath", '-WaitMutex', '-NoHotReloadFromIDE')
    foreach ($argument in $buildArguments) {
        if ($argument -match '["%!^&|<>\r\n]') { throw 'Engine/project build paths may contain spaces, but not cmd.exe control/expansion characters: double quote, %, !, ^, &, |, <, >, or a newline.' }
    }
    $buildCommand = '/d /s /c "' + (($buildArguments | ForEach-Object { '"' + $_ + '"' }) -join ' ') + '"'
    Write-Host "Building $EditorTarget (Win64 Development). Evidence: $runDirectory"
    Invoke-CheckedProcess -Executable (Join-Path $env:SystemRoot 'System32\cmd.exe') -CommandLine $buildCommand -WorkingDirectory $projectDirectory -LogStem (Join-Path $runDirectory 'Build') -TimeoutMinutes $BuildTimeoutMinutes

    # Run one namespace request: multiple queued Run requests are not supported.
    # Epic's current documented command is RunTest; Quit is queued after completion.
    $editorArguments = @($projectPath, '-unattended', '-NullRHI', '-NoSound', '-NoSplash', '-NoPause', '-stdout', '-FullStdOutLogOutput',
        '-ExecCmds=Automation RunTest PokemonNXT;Quit', '-TestExit=Automation Test Queue Empty',
        "-ReportExportPath=$reportDirectory", "-AbsLog=$(Join-Path $runDirectory 'UnrealAutomation.log')")
    $editorCommand = ConvertTo-UnrealCommandLine $editorArguments
    Write-Host 'Running real PokemonNXT Automation tests in UnrealEditor-Cmd.'
    Invoke-CheckedProcess -Executable $editor -CommandLine $editorCommand -WorkingDirectory $projectDirectory -LogStem (Join-Path $runDirectory 'Automation') -TimeoutMinutes $TestTimeoutMinutes

    $reportPath = Join-Path $reportDirectory 'index.json'
    if (-not (Test-Path -LiteralPath $reportPath -PathType Leaf)) { throw "Unreal did not produce a fresh Automation report: $reportPath. No tests have been accepted as passing." }
    $report = Get-Content -LiteralPath $reportPath -Raw | ConvertFrom-Json
    foreach ($countName in @('failed', 'notRun', 'inProcess')) {
        if ((Get-ReportCount $report $countName) -ne 0) { throw "Automation report contains $countName tests. Inspect $reportPath" }
    }
    $succeeded = Get-ReportCount $report 'succeeded'
    $withWarnings = Get-ReportCount $report 'succeededWithWarnings'
    $tests = @(Get-RequiredProperty $report 'tests')
    $requiredTests = @('PokemonNXT.Accounts.CryptoVectors', 'PokemonNXT.Accounts.OAEPEnvelope', 'PokemonNXT.Accounts.AutomaticHostChallenge', 'PokemonNXT.Accounts.SaveBounds', 'PokemonNXT.Network.JoinCodeValidation', 'PokemonNXT.Network.SessionIsolation', 'PokemonNXT.Network.ConfiguredServer', 'PokemonNXT.Rivals.Persistence', 'PokemonNXT.Gameplay.CommitAndHeldIdentity', 'PokemonNXT.Setup.EngineCompatibility', 'PokemonNXT.Network.FieldDeltas', 'PokemonNXT.Interface.CollectionQueries', 'PokemonNXT.Rankings.PersistenceAndCounters', 'PokemonNXT.Network.ContentAndAuthLimits', 'PokemonNXT.Interface.JournalAndDialogue', 'PokemonNXT.Setup.ColorTextures', 'PokemonNXT.Rendering.PixelProfile', 'PokemonNXT.Interface.PresentationLayout')
    if ($tests.Count -lt $requiredTests.Count -or ($succeeded + $withWarnings) -ne $tests.Count) { throw "Automation report has missing tests or inconsistent completion counts: $reportPath" }
    $seen = @{}
    foreach ($test in $tests) {
        $name = [string](Get-RequiredProperty $test 'fullTestPath')
        $state = [string](Get-RequiredProperty $test 'state')
        if (-not $name.StartsWith('PokemonNXT.', [StringComparison]::Ordinal) -or $seen.ContainsKey($name)) { throw "Unexpected or duplicate Automation test: $name" }
        $seen[$name] = $true
        if ($state -cne 'Success' -or (Get-ReportCount $test 'errors') -ne 0) { throw "Automation test did not pass cleanly: $name ($state). Inspect $reportPath" }
        foreach ($entry in @(Get-RequiredProperty $test 'entries')) {
            if ($null -eq $entry) { continue }
            $event = Get-RequiredProperty $entry 'event'
            if ([string](Get-RequiredProperty $event 'type') -eq 'Error') { throw "Automation error event in $name. Inspect $reportPath" }
        }
    }
    foreach ($requiredTest in $requiredTests) {
        if (-not $seen.ContainsKey($requiredTest)) { throw "Required Automation test is absent: $requiredTest. Ensure this plugin is enabled in the project." }
    }
    Write-Host "PASS: Editor build succeeded and $($tests.Count) real PokemonNXT tests passed ($withWarnings with warnings)."
    Write-Host "Report: $reportPath"
    Write-Host 'This validates the build and these tests only; gameplay, import, network security and load acceptance still require their own runs.'
    exit 0
} catch {
    [Console]::Error.WriteLine('FAIL: ' + $_.Exception.Message)
    exit 1
}
