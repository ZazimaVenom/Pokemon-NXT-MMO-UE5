#requires -Version 5.1
<#
.SYNOPSIS
Rebuild the updated PokemonNXT plugin in an existing Unreal Engine 5.8 project.
.DESCRIPTION
Close Unreal Editor and copy the complete fixed PokemonNXT folder into the
project's Plugins folder first. Double-click RebuildPlugin.cmd, or drag the
project's .uproject onto it. It builds and repairs generated world render assets.
Requires installed UE5.8 and its supported Visual Studio C++/Windows SDK toolchain.
Adds C++ Game and Editor source to a Blueprint-only host, keeps existing custom targets,
and sets packaging to build the selected Game target. Use -PackageWindows to also cook
and test a fresh, separate Windows package. The old packaged game is never modified.
Only this plugin's generated Binaries and Intermediate directories are removed.
Valid textures and unrelated actors are retained. Modified textures and generated maps/materials
are backed up before repair. Account saves are never removed.
#>
[CmdletBinding()]
param(
    [Parameter(Position=0)][string]$Project,
    [string]$EngineRoot,
    [string]$EditorTarget,
    [switch]$NoOpenEditor,
    [switch]$PackageWindows,
    [ValidateSet('Development','Shipping')][string]$Configuration='Development',
    [ValidateRange(1,720)][int]$BuildTimeoutMinutes=120,
    [ValidateRange(1,1440)][int]$RepairTimeoutMinutes=240
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')
. (Join-Path $PSScriptRoot 'EnsureGameTarget.ps1')
. (Join-Path $PSScriptRoot 'WindowsGameBuild.ps1')

function Select-ProjectFile {
    Add-Type -AssemblyName System.Windows.Forms
    $dialog=New-Object System.Windows.Forms.OpenFileDialog
    try {
        $dialog.Title='Select your existing Pokemon NXT Unreal project'
        $dialog.Filter='Unreal project (*.uproject)|*.uproject'
        $dialog.CheckFileExists=$true
        $dialog.Multiselect=$false
        if ($dialog.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK) { throw 'No project selected. Nothing was changed.' }
        return $dialog.FileName
    } finally { $dialog.Dispose() }
}
function Test-Engine58([string]$Candidate) {
    if ([string]::IsNullOrWhiteSpace($Candidate)) { return $false }
    $versionFile=Join-Path $Candidate 'Engine\Build\Build.version'
    if (!(Test-Path -LiteralPath $versionFile -PathType Leaf)) { return $false }
    try {
        $version=Get-Content -LiteralPath $versionFile -Raw | ConvertFrom-Json
        return ($version.MajorVersion -eq 5 -and $version.MinorVersion -eq 8 -and
            (Test-Path -LiteralPath (Join-Path $Candidate 'Engine\Build\BatchFiles\Build.bat') -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $Candidate 'Engine\Binaries\Win64\UnrealEditor.exe') -PathType Leaf))
    } catch { return $false }
}
function Find-Engine58([string]$Association) {
    $candidates=New-Object 'System.Collections.Generic.List[string]'
    $customKey=Get-ItemProperty -LiteralPath 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($null -ne $customKey -and ![string]::IsNullOrWhiteSpace($Association)) {
        $custom=$customKey.PSObject.Properties[$Association]
        if ($null -ne $custom -and $custom.Value) { $candidates.Add([string]$custom.Value) }
    }
    foreach ($key in @('HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8','HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\5.8')) {
        $installed=Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
        if ($null -ne $installed) {
            $directory=$installed.PSObject.Properties['InstalledDirectory']
            if ($null -ne $directory -and $directory.Value) { $candidates.Add([string]$directory.Value) }
        }
    }
    if ($null -ne $customKey) {
        foreach ($property in $customKey.PSObject.Properties) {
            if ($property.Name -notlike 'PS*' -and $property.Value -is [string]) { $candidates.Add([string]$property.Value) }
        }
    }
    if ($env:ProgramData) {
        $launcherFile=Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
        if (Test-Path -LiteralPath $launcherFile -PathType Leaf) {
            try {
                $launcher=Get-Content -LiteralPath $launcherFile -Raw | ConvertFrom-Json
                foreach ($entry in $launcher.InstallationList) {
                    if ($entry.AppName -eq 'UE_5.8' -and $entry.InstallLocation) { $candidates.Add([string]$entry.InstallLocation) }
                }
            } catch { Write-Verbose 'Could not read the Epic Launcher installation list.' }
        }
    }
    if ($env:ProgramFiles) { $candidates.Add((Join-Path $env:ProgramFiles 'Epic Games\UE_5.8')) }
    foreach ($candidate in $candidates) { if (Test-Engine58 $candidate) { return $candidate } }
    Add-Type -AssemblyName System.Windows.Forms
    $dialog=New-Object System.Windows.Forms.FolderBrowserDialog
    try {
        $dialog.Description='Select your Unreal Engine 5.8 installation (for example C:\Program Files\Epic Games\UE_5.8)'
        $dialog.ShowNewFolderButton=$false
        if ($dialog.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK) { throw 'No Unreal Engine installation selected. Nothing was changed.' }
        return $dialog.SelectedPath
    } finally { $dialog.Dispose() }
}

$runDirectory=$null
try {
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { throw 'RebuildPlugin requires Windows, Unreal Engine 5.8 and its supported C++ toolchain.' }
    $pluginDirectory=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\','/')
    if ([string]::IsNullOrWhiteSpace($Project)) {
        # Installed layout: Project/Plugins/PokemonNXT/Tools/RebuildPlugin.ps1.
        $pluginsParent=Split-Path -Parent $pluginDirectory
        if ((Split-Path -Leaf $pluginsParent) -ieq 'Plugins') {
            $projectCandidates=@(Get-ChildItem -LiteralPath (Split-Path -Parent $pluginsParent) -Filter '*.uproject' -File)
            if ($projectCandidates.Count -eq 1) { $Project=$projectCandidates[0].FullName }
        }
        if ([string]::IsNullOrWhiteSpace($Project)) { $Project=Select-ProjectFile }
    }
    $projectPath=(Resolve-Path -LiteralPath $Project).ProviderPath
    if ([IO.Path]::GetExtension($projectPath) -ine '.uproject') { throw 'Select the existing .uproject file.' }
    $projectDirectory=Split-Path -Parent $projectPath
    $installedPlugin=[IO.Path]::GetFullPath((Join-Path $projectDirectory 'Plugins\PokemonNXT')).TrimEnd('\','/')
    if (!$pluginDirectory.Equals($installedPlugin,[StringComparison]::OrdinalIgnoreCase)) {
        throw "Copy this complete PokemonNXT folder into '$projectDirectory\Plugins' first, replacing the old plugin files. Then run RebuildPlugin.cmd from '$installedPlugin'. This tool does not install a plugin into another project."
    }
    foreach ($required in @('PokemonNXT.uplugin','Source\PokemonNXTRuntime\PokemonNXTRuntime.Build.cs','Source\PokemonNXTEditor\PokemonNXTEditor.Build.cs')) {
        if (!(Test-Path -LiteralPath (Join-Path $installedPlugin $required) -PathType Leaf)) { throw "The fixed plugin is incomplete: $required" }
    }
    $projectData=Get-Content -LiteralPath $projectPath -Raw | ConvertFrom-Json
    $associationProperty=$projectData.PSObject.Properties['EngineAssociation']
    $association=if ($null -ne $associationProperty) { [string]$associationProperty.Value } else { '' }
    $pluginList=$projectData.PSObject.Properties['Plugins']
    if ($null -ne $pluginList) {
        foreach ($entry in $pluginList.Value) {
            if ($entry.Name -eq 'PokemonNXT' -and $entry.PSObject.Properties['Enabled'] -and $entry.Enabled -eq $false) {
                throw 'PokemonNXT is disabled in this .uproject. Enable the plugin before rebuilding.'
            }
        }
    }
    if ([string]::IsNullOrWhiteSpace($EngineRoot)) { $EngineRoot=Find-Engine58 $association }
    if (!(Test-Engine58 $EngineRoot)) { throw 'Select an installed Unreal Engine 5.8 folder containing Engine\Build\Build.version and the Win64 editor.' }
    $enginePath=(Resolve-Path -LiteralPath $EngineRoot).ProviderPath
    $buildScript=Join-Path $enginePath 'Engine\Build\BatchFiles\Build.bat'
    if (@(Get-Process -Name 'UnrealEditor','UnrealEditor-Cmd' -ErrorAction SilentlyContinue).Count -gt 0) {
        throw 'Close Unreal Editor and any UnrealEditor-Cmd process, then run RebuildPlugin.cmd again. No files were removed.'
    }
    # Content-only projects need a permanent native host before UBT selects a target.
    $gameTarget=Ensure-NXTGameTarget -Project $projectPath -Configuration $Configuration
    Write-Host "Win64 Game target: $gameTarget"
    if ([string]::IsNullOrWhiteSpace($EditorTarget)) {
        $targetFiles=@()
        $sourceDirectory=Join-Path $projectDirectory 'Source'
        if (Test-Path -LiteralPath $sourceDirectory -PathType Container) {
            $targetFiles=@(Get-ChildItem -LiteralPath $sourceDirectory -Filter '*.Target.cs' -File -Recurse |
                Where-Object { (Get-Content -LiteralPath $_.FullName -Raw) -match '\bType\s*=\s*(?:UnrealBuildTool\s*\.\s*)?TargetType\s*\.\s*Editor\b' })
        }
        if ($targetFiles.Count -eq 1) { $EditorTarget=$targetFiles[0].Name -replace '\.Target\.cs$','' }
        elseif ($targetFiles.Count -gt 1) { throw 'This project has several Editor targets. Run Tools\RebuildPlugin.ps1 with -EditorTarget followed by the intended target name.' }
        else {
            throw 'This project has no identifiable Editor .Target.cs in Source. Supply its native Editor target with -EditorTarget.'
        }
    }
    if ($EditorTarget -notmatch '^[A-Za-z_][A-Za-z0-9_]*$') { throw 'EditorTarget must be a C++ target name without an extension or path.' }
    $buildArguments=@($buildScript,$EditorTarget,'Win64','Development',"-Project=$projectPath",'-WaitMutex','-NoHotReloadFromIDE','-NoUBTMakefiles','-NoEngineChanges')
    foreach ($argument in $buildArguments) {
        if ($argument -match '["%!^&|<>\r\n]') { throw 'Engine/project build paths may contain spaces, but not double quotes, %, !, ^, &, |, <, >, or newlines.' }
    }
    # Resolve every cleanup target and reject redirected directories before any removal.
    $cleanup=@()
    foreach ($name in @('Binaries','Intermediate')) {
        $directory=Join-Path $installedPlugin $name
        if (Test-Path -LiteralPath $directory) {
            $item=Get-Item -LiteralPath $directory -Force
            if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Refusing to clean a file or redirected directory: $directory" }
            $redirected=@(Get-ChildItem -LiteralPath $directory -Force -Recurse | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })
            if ($redirected.Count -gt 0) { throw "Refusing to clean a generated directory containing a link: $directory" }
            $cleanup+=$directory
        }
    }
    $runDirectory=Join-Path $projectDirectory ('Saved\PokemonNXTRebuild\'+[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ')+'_'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $runDirectory | Out-Null
    Write-Host "Project: $projectPath"
    Write-Host "Engine:  $enginePath"
    Write-Host 'Rebuilding the updated plugin. UE5.8-compatible Visual Studio C++ build tools and Windows SDK must already be installed.'
    Write-Host "Build logs: $runDirectory"
    foreach ($directory in $cleanup) { Remove-Item -LiteralPath $directory -Recurse -Force }
    $buildCommand='/d /s /c "'+(($buildArguments | ForEach-Object { '"'+$_+'"' }) -join ' ')+'"'
    Invoke-CheckedProcess -Executable (Join-Path $env:SystemRoot 'System32\cmd.exe') -CommandLine $buildCommand -WorkingDirectory $projectDirectory -LogStem (Join-Path $runDirectory 'Build') -TimeoutMinutes $BuildTimeoutMinutes
    foreach ($module in @('PokemonNXTRuntime','PokemonNXTEditor')) {
        $binary=Join-Path $installedPlugin ('Binaries\Win64\UnrealEditor-'+$module+'.dll')
        if (!(Test-Path -LiteralPath $binary -PathType Leaf)) { throw "Build returned successfully but the updated plugin module is missing: $binary. Inspect the build log." }
    }
    $editorCmd=Join-Path $enginePath 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    if (!(Test-Path -LiteralPath $editorCmd -PathType Leaf)) { throw "Required world repair executable is missing: $editorCmd" }
    $reportPath=Join-Path $runDirectory 'WorldRepair.json'
    $repairLog=Join-Path $runDirectory 'WorldRepair-Unreal.log'
    Write-Host 'Checking color settings on all PNGs and repairing the unlit sprite materials. The first upgrade may rewrite thousands of texture packages.'
    Write-Host 'The first import or shader compilation may take time. Previous generated packages are backed up under Saved/PokemonNXTRepairBackups.'
    $repairArguments=@($projectPath,'-run=NXTSetup','-unattended','-nop4','-NoSplash','-NoSound','-AllowCommandletRendering','-stdout','-FullStdOutLogOutput',"-Report=$reportPath","-AbsLog=$repairLog")
    Invoke-CheckedProcess -Executable $editorCmd -CommandLine (ConvertTo-UnrealCommandLine $repairArguments) -WorkingDirectory $projectDirectory -LogStem (Join-Path $runDirectory 'WorldRepair') -TimeoutMinutes $RepairTimeoutMinutes
    if (!(Test-Path -LiteralPath $reportPath -PathType Leaf)) { throw "World repair did not produce a verification report: $reportPath" }
    $report=Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 | ConvertFrom-Json
    $manifestPath=Join-Path $installedPlugin 'Content\Data\import_manifest.json'
    $manifest=Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
    $expectedPackages=@($manifest.assets | Where-Object { $_.PSObject.Properties['package'] -and $_.package }).Count
    $expectedTextures=@($manifest.assets | Where-Object { $_.source -like '*.png' -and $_.PSObject.Properties['package'] -and $_.package }).Count
    if ($report.status -cne 'PASS' -or $report.setup_completed -ne $true -or $report.content_verified -ne $true -or
        $expectedTextures -le 0 -or $report.color_textures_verified -ne $true -or $report.verified_color_textures -ne $expectedTextures -or
        $report.native_materials_verified -ne $true -or $report.material_shaders_verified -ne $true -or $report.map_render_assets_verified -ne $true -or
        $report.imported_packages -ne $expectedPackages -or $report.map_actors -ne $manifest.maps.Count) {
        throw "The world render repair did not pass verification. Inspect $reportPath and $repairLog"
    }
    Set-NXTGamePackaging -Project $projectPath -GameTarget $gameTarget
    Write-Host 'SUCCESS: Updated plugin built; world map assets, generated sprite materials and shaders were repaired and verified.'
    Write-Host "Verified $expectedTextures color textures. Repaired $($report.repaired_color_textures) existing textures. Corrected $($report.corrected_normal_maps) normal-map classifications."
    Write-Host "Repair report: $reportPath"
    Write-Host 'Account saves and unrelated level actors were preserved.'
    if ($PackageWindows) {
        & (Join-Path $PSScriptRoot 'PackageGame.ps1') -EngineRoot $enginePath -Project $projectPath -Configuration $Configuration
    } elseif (!$NoOpenEditor) {
        Write-Host 'Game source and packaging settings are ready. Use Platforms > Windows > Package Project to build a fresh game.'
        $editor=Join-Path $enginePath 'Engine\Binaries\Win64\UnrealEditor.exe'
        Start-Process -FilePath $editor -ArgumentList (ConvertTo-UnrealCommandLine @($projectPath)) -WorkingDirectory $projectDirectory | Out-Null
    }
    exit 0
} catch {
    [Console]::Error.WriteLine('FAILED: '+$_.Exception.Message)
    if ($runDirectory) { Write-Host "Build logs: $runDirectory" }
    exit 1
}
