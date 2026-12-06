#requires -Version 5.1
<#
.SYNOPSIS
Runs a real listen host and two separate native Pokemon NXT clients on loopback.
.DESCRIPTION
Requires an already built Development Editor project with imported content.
Creates a separate disposable project and retains its evidence. Never reads or
copies the source project's Saved directory. Does not build, import, open ports,
change firewall rules, or claim a pass without fresh native per-role results.
This script has NOT been executed in the authoring workspace (no UE/PowerShell).
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$EngineRoot,
    [Parameter(Mandatory=$true)][string]$Project,
    [string]$OutputRoot,
    [ValidateRange(1024,65535)][int]$Port = 17777,
    [ValidateRange(0,5000)][int]$RivalCount = 0,
    [ValidateRange(120,900)][int]$TimeoutSeconds = 600
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')

function Get-LiveProperty($Object, [string]$Name) {
    if ($null -eq $Object) { throw "Live report has a null object; required field: $Name" }
    $property = $Object.PSObject.Properties[$Name]
    if ($null -eq $property -or $null -eq $property.Value) { throw "Live report is missing '$Name'." }
    return $property.Value
}
function Write-LiveJson([string]$Path, $Value) {
    $text = ConvertTo-Json -InputObject $Value -Depth 12
    [IO.File]::WriteAllText($Path, $text, (New-Object Text.UTF8Encoding $false))
}
function Get-IniValue([string]$Path, [string]$Section, [string]$Key, [string]$Fallback) {
    $value = $Fallback
    $inside = $false
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        foreach ($line in [IO.File]::ReadAllLines($Path)) {
            $trimmed = $line.Trim()
            if ($trimmed -match '^\[(.+)\]$') { $inside = $Matches[1] -ieq $Section; continue }
            if ($inside -and $trimmed -match '^([^;#=]+?)\s*=\s*(.*?)\s*$' -and $Matches[1].Trim() -ieq $Key) {
                $value = $Matches[2].Trim('"')
            }
        }
    }
    return $value
}
function Set-LiveIni([string]$Path, [string]$Section, [System.Collections.IDictionary]$Values) {
    $lines = New-Object 'System.Collections.Generic.List[string]'
    $inside = $false
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        foreach ($line in [IO.File]::ReadAllLines($Path)) {
            if ($line.Trim() -match '^\[(.+)\]$') { $inside = $Matches[1] -ieq $Section }
            if ($inside -and $line.Trim() -match '^([^;#=]+?)\s*=') {
                if ($Values.Contains($Matches[1].Trim())) { continue }
            }
            $lines.Add($line)
        }
    }
    # Unreal merges repeated section headers. Removing all earlier occurrences
    # of these exact keys avoids a stale duplicate winning in copied config.
    $lines.Add('')
    $lines.Add('[' + $Section + ']')
    foreach ($key in $Values.Keys) { $lines.Add([string]$key + '=' + [string]$Values[$key]) }
    [IO.File]::WriteAllLines($Path, $lines, (New-Object Text.UTF8Encoding $false))
}
function Assert-LiveMap([string]$Package, [string]$ProjectDirectory) {
    if ($Package -notmatch '^/Game/([A-Za-z0-9_]+/)*[A-Za-z0-9_]+$') {
        throw "Live acceptance currently requires imported /Game map packages; got '$Package'."
    }
    $relative = $Package.Substring(6).Replace('/', '\') + '.umap'
    if (-not (Test-Path -LiteralPath (Join-Path (Join-Path $ProjectDirectory 'Content') $relative) -PathType Leaf)) {
        throw "Missing imported map $Package. Run Tools/SetupProject.ps1 first."
    }
}
function Start-LiveRole([string]$Role) {
    $log = Join-Path $runDirectory ($Role + '.Unreal.log')
    $arguments = @($isolatedProject, '-game', '-windowed', '-ResX=640', '-ResY=360',
        '-unattended', '-nosplash', '-NoSound', '-nop4', '-stdout', '-FullStdOutLogOutput',
        '-MULTIHOME=127.0.0.1', "-NXTLiveRole=$Role", "-NXTLiveRun=$runId",
        "-NXTLiveDirectory=$runDirectory", "-NXTLivePort=$Port", "-NXTLiveTimeout=$TimeoutSeconds", "-AbsLog=$log")
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $editor
    $info.Arguments = ConvertTo-UnrealCommandLine $arguments
    $info.WorkingDirectory = $isolatedDirectory
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = New-Object Diagnostics.Process
    $process.StartInfo = $info
    $startedUtc = [DateTime]::UtcNow
    if (-not $process.Start()) { $process.Dispose(); throw "Could not start native role $Role." }
    $record = [pscustomobject]@{
        Role=$Role; Process=$process; StartedUtc=$startedUtc; Pid=$process.Id
        Stdout=$process.StandardOutput.ReadToEndAsync(); Stderr=$process.StandardError.ReadToEndAsync()
        PeakWorkingSetBytes=[long]0; PeakPrivateBytes=[long]0; ExitCode=$null
    }
    $ownedProcesses.Add($record)
    Write-Host "Started $Role (PID $($record.Pid))."
    return $record
}
function Stop-OwnedLiveProcesses {
    foreach ($record in $ownedProcesses) {
        $process = $record.Process
        if (-not $process.HasExited) {
            # Never search/kill by executable name: only processes started here.
            & (Join-Path $env:SystemRoot 'System32\taskkill.exe') /PID $record.Pid /T /F | Out-Null
            if (-not $process.WaitForExit(10000)) { $process.Kill(); $null = $process.WaitForExit(10000) }
        }
    }
}
function Test-LiveIdentity($Report, [string]$Role) {
    if ((Get-LiveProperty $Report 'schema') -ne 1 -or
        [string](Get-LiveProperty $Report 'runId') -cne $runId -or
        [string](Get-LiveProperty $Report 'role') -cne $Role) {
        throw "Mismatched native report for $Role; this run requires fresh schema 1 evidence."
    }
}
function Read-LiveResult($Record) {
    $path = Join-Path $runDirectory ($Record.Role + '.result.json')
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Native role $($Record.Role) produced no result: $path" }
    $file = Get-Item -LiteralPath $path
    if ($file.LastWriteTimeUtc -lt $Record.StartedUtc.AddSeconds(-2)) { throw "Stale native result: $path" }
    $report = [IO.File]::ReadAllText($path) | ConvertFrom-Json
    Test-LiveIdentity $report $Record.Role
    if ([string](Get-LiveProperty $report 'status') -cne 'passed') {
        throw "Native role $($Record.Role) failed: $([string](Get-LiveProperty $report 'message'))"
    }
    $checks = @(Get-LiveProperty $report 'checks')
    if ($checks.Count -eq 0) { throw "Native role $($Record.Role) reported no completed checks." }
    $seen = @{}
    foreach ($check in $checks) {
        $name = [string](Get-LiveProperty $check 'name')
        $passed = Get-LiveProperty $check 'passed'
        if ([string]::IsNullOrWhiteSpace($name) -or $seen.ContainsKey($name) -or $passed -isnot [bool] -or -not $passed) {
            throw "Invalid, duplicate or failed native check for $($Record.Role): '$name'."
        }
        $seen[$name] = $true
    }
    $required = @('isolated_saved','main_menu','account_created','world_joined','starter_received','walkable_spawn','map_renderer_ready','trainer_camera_ready','scene_pixels_visible','movement')
    if ($Record.Role -ceq 'host') {
        $required += @('listen_loopback','two_remote_accounts','authenticated_remote_connections','configured_rivals','clients_completed')
    } else {
        $required += @('configured_address_join','authenticated_remote_connection','peer_replication','chat_received','duel_turn','duel_conceded','duel_restored','trade_committed','manual_save','reconnect_identity')
    }
    foreach ($name in $required) {
        if (-not $seen.ContainsKey($name)) { throw "Required native check '$name' is absent for $($Record.Role)." }
    }
    $scene = Get-LiveProperty $report 'scene'
    if ((Get-LiveProperty $scene 'includesUI') -ne $false -or
        (Get-LiveProperty $scene 'saved') -ne $true -or
        (Get-LiveProperty $scene 'worldPixels') -ne $true) { throw "Missing scene-only pixel evidence for $($Record.Role)." }
    $sceneFile = [string](Get-LiveProperty $scene 'file')
    if ($sceneFile -notmatch ('^' + [regex]::Escape($Record.Role) + '\.scene-[1-3]\.png$')) { throw "Invalid scene screenshot name for $($Record.Role)." }
    $scenePath = Join-Path $runDirectory $sceneFile
    if (-not (Test-Path -LiteralPath $scenePath -PathType Leaf) -or (Get-Item -LiteralPath $scenePath).Length -le 0) { throw "Missing actual scene screenshot: $scenePath" }
    if ((Get-Item -LiteralPath $scenePath).LastWriteTimeUtc -lt $Record.StartedUtc.AddSeconds(-2)) { throw "Stale scene screenshot: $scenePath" }
    return $report
}

$ownedProcesses = New-Object 'System.Collections.Generic.List[object]'
$memorySamples = New-Object 'System.Collections.Generic.List[object]'
$runDirectory = $null
$runId = [Guid]::NewGuid().ToString('N')
$failure = $null
$summary = $null
try {
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { throw 'Live acceptance requires Windows and Unreal Engine 5.8.' }
    $enginePath = (Resolve-Path -LiteralPath $EngineRoot).ProviderPath
    $projectPath = (Resolve-Path -LiteralPath $Project).ProviderPath
    if ([IO.Path]::GetExtension($projectPath) -ine '.uproject') { throw 'Project must be an existing .uproject file.' }
    $projectDirectory = Split-Path -Parent $projectPath
    $editor = Join-Path $enginePath 'Engine\Binaries\Win64\UnrealEditor.exe'
    $versionPath = Join-Path $enginePath 'Engine\Build\Build.version'
    $pluginDirectory = Join-Path $projectDirectory 'Plugins\PokemonNXT'
    foreach ($requiredFile in @($editor, $versionPath,
        (Join-Path $pluginDirectory 'PokemonNXT.uplugin'),
        (Join-Path $pluginDirectory 'Binaries\Win64\UnrealEditor-PokemonNXTRuntime.dll'),
        (Join-Path $pluginDirectory 'Content\Data\import_manifest.json'))) {
        if (-not (Test-Path -LiteralPath $requiredFile -PathType Leaf)) { throw "Required prepared-project file is missing: $requiredFile. Run SetupProject.ps1 with this plugin version first." }
    }
    $version = [IO.File]::ReadAllText($versionPath) | ConvertFrom-Json
    if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 8) { throw 'Select an Unreal Engine 5.8 installation.' }
    $descriptor = [IO.File]::ReadAllText($projectPath) | ConvertFrom-Json
    if ($descriptor.PSObject.Properties['Plugins']) {
        foreach ($entry in @($descriptor.Plugins)) {
            if ($entry.Name -eq 'PokemonNXT' -and $entry.PSObject.Properties['Enabled'] -and -not $entry.Enabled) {
                throw 'PokemonNXT is disabled in this project. Enable it and run SetupProject.ps1 first.'
            }
        }
    }
    $sourceGameIni = Join-Path $projectDirectory 'Config\DefaultGame.ini'
    $settingsSection = '/Script/PokemonNXTRuntime.NXTSettings'
    $mainMenu = Get-IniValue $sourceGameIni $settingsSection 'MainMenuMap' '/Game/PokemonNXT/Maps/MainMenu'
    $openWorld = Get-IniValue $sourceGameIni $settingsSection 'OpenWorldMap' '/Game/PokemonNXT/Maps/OpenWorld'
    Assert-LiveMap $mainMenu $projectDirectory
    Assert-LiveMap $openWorld $projectDirectory
    if ($mainMenu -ieq $openWorld) { throw 'MainMenu and OpenWorld must be distinct imported maps.' }
    # This probe does not reserve the port. A later collision fails the real run.
    $probe = New-Object Net.Sockets.UdpClient
    try { $probe.ExclusiveAddressUse = $true; $probe.Client.Bind((New-Object -TypeName Net.IPEndPoint -ArgumentList @([Net.IPAddress]::Loopback, $Port))) }
    finally { $probe.Dispose() }

    if ([string]::IsNullOrWhiteSpace($OutputRoot)) { $OutputRoot = Join-Path ([IO.Path]::GetTempPath()) 'PokemonNXTLiveAcceptance' }
    $outputPath = [IO.Path]::GetFullPath($OutputRoot)
    $sourcePrefix = $projectDirectory.TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
    if ($outputPath.Equals($projectDirectory, [StringComparison]::OrdinalIgnoreCase) -or $outputPath.StartsWith($sourcePrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'OutputRoot must be outside the source project so the test cannot reuse its Saved state.'
    }
    $runDirectory = Join-Path $outputPath ([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ') + '_' + $runId)
    $isolatedDirectory = Join-Path $runDirectory 'Project'
    $isolatedProject = Join-Path $isolatedDirectory ([IO.Path]::GetFileName($projectPath))
    New-Item -ItemType Directory -Path $isolatedDirectory | Out-Null
    Copy-Item -LiteralPath $projectPath -Destination $isolatedProject
    Copy-Item -LiteralPath $versionPath -Destination (Join-Path $runDirectory 'Build.version')
    $configDirectory = Join-Path $isolatedDirectory 'Config'
    if (Test-Path -LiteralPath (Join-Path $projectDirectory 'Config') -PathType Container) {
        Copy-Item -LiteralPath (Join-Path $projectDirectory 'Config') -Destination $configDirectory -Recurse
    } else { New-Item -ItemType Directory -Path $configDirectory | Out-Null }
    # Preserve the original project filename so existing project Editor DLLs load.
    # Content/build/plugin trees are reused through junctions; Saved never is.
    $junctions = New-Object 'System.Collections.Generic.List[object]'
    foreach ($name in @('Content','Plugins','Binaries','Source')) {
        $target = Join-Path $projectDirectory $name
        if (Test-Path -LiteralPath $target -PathType Container) {
            $link = Join-Path $isolatedDirectory $name
            New-Item -ItemType Junction -Path $link -Target $target | Out-Null
            $junctions.Add([pscustomobject]@{path=$link; target=$target})
        }
    }
    $saved = Join-Path $isolatedDirectory 'Saved'
    New-Item -ItemType Directory -Path $saved | Out-Null
    if (((Get-Item -LiteralPath $saved).Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Isolated Saved must be a new physical directory.' }
    Set-LiveIni (Join-Path $configDirectory 'DefaultGame.ini') $settingsSection ([ordered]@{
        PublicHost='127.0.0.1'; BindAddress='127.0.0.1'; GamePort=$Port; PlayerCap=100
        bAllowRegistration='True'; RivalCount=$RivalCount; MainMenuMap=$mainMenu; OpenWorldMap=$openWorld
    })
    Set-LiveIni (Join-Path $configDirectory 'DefaultEngine.ini') '/Script/EngineSettings.GameMapsSettings' ([ordered]@{
        GameDefaultMap=$mainMenu; ServerDefaultMap=$openWorld; EditorStartupMap=$mainMenu
        GameInstanceClass='/Script/Engine.GameInstance'
        GlobalDefaultGameMode='/Script/PokemonNXTRuntime.NXTMenuGameMode'
    })
    Set-LiveIni (Join-Path $configDirectory 'DefaultEngine.ini') 'PacketHandlerComponents' ([ordered]@{EncryptionComponent=''})
    Set-LiveIni (Join-Path $configDirectory 'DefaultEngine.ini') 'SystemSettings' ([ordered]@{'net.AllowEncryption'=0})
    Write-LiveJson (Join-Path $runDirectory 'nxt-live-acceptance.json') ([ordered]@{
        schema=1; runId=$runId; projectFile=$isolatedProject; port=$Port; rivalCount=$RivalCount
        sourceProject=$projectPath; createdUtc=[DateTime]::UtcNow.ToString('o'); junctions=$junctions.ToArray()
    })
    Write-Host "Running three real native game processes on 127.0.0.1:$Port with $RivalCount configured rivals."
    Write-Host "Evidence and disposable project: $runDirectory"
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $hostRecord = Start-LiveRole 'host'
    $null = Start-LiveRole 'client_a'
    $null = Start-LiveRole 'client_b'
    $nextSample = 0
    $nextStatus = 15
    while ($true) {
        $running = 0
        foreach ($record in $ownedProcesses) {
            $process = $record.Process
            if (-not $process.HasExited) {
                $running++
                if ($timer.Elapsed.TotalSeconds -ge $nextSample) {
                    try {
                        $process.Refresh()
                        $working = [long]$process.WorkingSet64
                        $private = [long]$process.PrivateMemorySize64
                        $record.PeakWorkingSetBytes = [Math]::Max($record.PeakWorkingSetBytes, [long]$process.PeakWorkingSet64)
                        $record.PeakPrivateBytes = [Math]::Max($record.PeakPrivateBytes, $private)
                        $memorySamples.Add([pscustomobject]@{elapsedSeconds=[Math]::Round($timer.Elapsed.TotalSeconds,2); role=$record.Role; workingSetBytes=$working; privateBytes=$private})
                    } catch { if (-not $process.HasExited) { throw } }
                }
            } elseif ($null -eq $record.ExitCode) {
                $record.ExitCode = $process.ExitCode
                if ($record.ExitCode -ne 0) { throw "Native role $($record.Role) exited with code $($record.ExitCode)." }
                $null = Read-LiveResult $record
            }
            $resultPath = Join-Path $runDirectory ($record.Role + '.result.json')
            if (Test-Path -LiteralPath $resultPath -PathType Leaf) {
                $earlyReport = [IO.File]::ReadAllText($resultPath) | ConvertFrom-Json
                Test-LiveIdentity $earlyReport $record.Role
                if ([string](Get-LiveProperty $earlyReport 'status') -ceq 'failed') {
                    throw "Native role $($record.Role) failed: $([string](Get-LiveProperty $earlyReport 'message'))"
                }
            }
        }
        if ($timer.Elapsed.TotalSeconds -ge $nextSample) { $nextSample = $timer.Elapsed.TotalSeconds + 2 }
        if ($running -eq 0) { break }
        if ($timer.Elapsed.TotalSeconds -ge $TimeoutSeconds + 30) { throw "Live acceptance exceeded $TimeoutSeconds seconds plus a 30-second shutdown allowance." }
        if ($timer.Elapsed.TotalSeconds -ge $nextStatus) {
            Write-Host ("Live acceptance: {0:N0}s elapsed, {1} owned processes running." -f $timer.Elapsed.TotalSeconds, $running)
            $nextStatus += 15
        }
        Start-Sleep -Milliseconds 250
    }
    $reports = @($ownedProcesses | ForEach-Object { Read-LiveResult $_ })
    # Native reports are required, but engine failures must also fail acceptance.
    foreach ($record in $ownedProcesses) {
        $unrealLog = Join-Path $runDirectory ($record.Role + '.Unreal.log')
        if (-not (Test-Path -LiteralPath $unrealLog -PathType Leaf)) { throw "Missing Unreal log for $($record.Role)." }
        $errorLines = @(Select-String -LiteralPath $unrealLog -Pattern 'Fatal error:|Unhandled Exception:|Assertion failed:|Ensure condition failed:|^.*Log[A-Za-z0-9_]+:\s+Error:' | Select-Object -First 10)
        if ($errorLines.Count -gt 0) { throw "Unreal log contains an error/assertion for $($record.Role). Inspect $unrealLog" }
    }
    $summary = [ordered]@{schema=1; runId=$runId; status='passed'; scope='three-process-loopback-native-smoke';
        elapsedSeconds=[Math]::Round($timer.Elapsed.TotalSeconds,2); port=$Port; rivalCount=$RivalCount;
        roles=$reports; limitations=@('No UI pixel/input acceptance','No public internet/NAT acceptance','No 100-player or six-hour load acceptance','No packet capture or trade crash-recovery acceptance')}
} catch {
    $failure = $_.Exception.Message
    [Console]::Error.WriteLine('FAIL: ' + $failure)
} finally {
    try { Stop-OwnedLiveProcesses } catch { if ($null -eq $failure) { $failure = 'Could not stop an owned test process: ' + $_.Exception.Message } }
    foreach ($record in $ownedProcesses) {
        try {
            if ($record.Process.HasExited) {
                $record.Process.WaitForExit()
                $record.ExitCode = $record.Process.ExitCode
                [IO.File]::WriteAllText((Join-Path $runDirectory ($record.Role + '.stdout.log')), $record.Stdout.GetAwaiter().GetResult())
                [IO.File]::WriteAllText((Join-Path $runDirectory ($record.Role + '.stderr.log')), $record.Stderr.GetAwaiter().GetResult())
            }
        } catch { if ($null -eq $failure) { $failure = 'Could not save process evidence: ' + $_.Exception.Message } }
        finally { $record.Process.Dispose() }
    }
    if ($null -ne $runDirectory -and (Test-Path -LiteralPath $runDirectory -PathType Container)) {
        if ($null -ne $failure) { $summary = [ordered]@{schema=1; runId=$runId; status='failed'; scope='three-process-loopback-native-smoke'; message=$failure} }
        try {
            Write-LiveJson (Join-Path $runDirectory 'processes.json') ([ordered]@{schema=1; runId=$runId;
                processes=@($ownedProcesses | ForEach-Object { [ordered]@{role=$_.Role; pid=$_.Pid; startedUtc=$_.StartedUtc.ToString('o'); exitCode=$_.ExitCode; peakWorkingSetBytes=$_.PeakWorkingSetBytes; peakPrivateBytes=$_.PeakPrivateBytes} }); samples=$memorySamples.ToArray()})
            if ($null -ne $summary) { Write-LiveJson (Join-Path $runDirectory 'summary.json') $summary }
        } catch { $failure = 'Could not save final evidence: ' + $_.Exception.Message; [Console]::Error.WriteLine($failure) }
        Write-Host "Evidence retained: $runDirectory"
        Write-Host 'No directory tree is deleted. The disposable Project contains junctions to original build/content directories; do not recursively delete through those links.'
    }
}
if ($null -ne $failure) { exit 1 }
Write-Host 'PASS: the native listen host and both separate clients completed their reported gameplay checks and exited cleanly.'
Write-Host 'This result covers the three-process loopback scenario only; it is not public-server or population/soak acceptance.'
exit 0
