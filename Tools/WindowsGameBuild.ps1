#requires -Version 5.1
# Source configuration and cooked Win64 package checks. Dot sourcing this
# helper never edits a project, builds a target or starts a process.
function Set-NXTGamePackaging {
    param([Parameter(Mandatory=$true)][string]$Project,
          [Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z_][A-Za-z0-9_]*$')][string]$GameTarget)
    $root=Split-Path -Parent $Project
    $config=Join-Path $root 'Config'
    $ini=Join-Path $config 'DefaultGame.ini'
    $section='[/Script/UnrealEd.ProjectPackagingSettings]'
    $previous=''
    if (Test-Path -LiteralPath $ini) {
        $item=Get-Item -LiteralPath $ini -Force
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Expected a regular configuration file at $ini" }
        $previous=[IO.File]::ReadAllText($ini)
    }
    # Some releases export the actual class path. Use the section emitted
    # by setup if the project contains only that spelling.
    if ($previous -match '(?im)^\s*\[/Script/DeveloperToolSettings\.ProjectPackagingSettings\]\s*$' -and
        $previous -notmatch '(?im)^\s*\[/Script/UnrealEd\.ProjectPackagingSettings\]\s*$') {
        $section='[/Script/DeveloperToolSettings.ProjectPackagingSettings]'
    }
    # SaveConfig can place keys in any order. Keep every other setting,
    # including custom maps, always-cook paths, compression, and encryption.
    $newline=if ($previous.Contains("`r`n") -or !$previous) { "`r`n" } else { "`n" }
    $lines=New-Object 'System.Collections.Generic.List[string]'
    $inside=$false
    $found=$false
    foreach ($line in ($previous -split '\r?\n')) {
        $trim=$line.Trim()
        if ($trim -match '^\[.+\]$') {
            $inside=$trim -ieq $section
            $lines.Add($line)
            if ($inside -and !$found) {
                $lines.Add('Build=Always')
                $lines.Add("BuildTarget=$GameTarget")
                $found=$true
            }
        } elseif (!$inside -or $trim -notmatch '^(Build|BuildTarget)\s*=') {
            $lines.Add($line)
        }
    }
    if (!$found) {
        $lines.Add($section)
        $lines.Add('Build=Always')
        $lines.Add("BuildTarget=$GameTarget")
        $lines.Add('')
    }
    $updated=$lines -join $newline
    if ($updated -ceq $previous) { return }
    [void][IO.Directory]::CreateDirectory($config)
    $id=[Guid]::NewGuid().ToString('N')
    $tmp=$ini+'.'+$id+'.tmp'
    try {
        [IO.File]::WriteAllText($tmp,$updated,(New-Object Text.UTF8Encoding $false))
        if ([IO.File]::Exists($ini)) {
            if ([IO.File]::ReadAllText($ini) -cne $previous) { throw 'DefaultGame.ini changed while preparing the Game target. Close Unreal and retry.' }
            $backup=Join-Path $root ('Saved\PokemonNXTGameTarget\'+$id)
            [void][IO.Directory]::CreateDirectory($backup)
            [IO.File]::Replace($tmp,$ini,(Join-Path $backup 'DefaultGame.ini.bak'))
            Write-Host "Previous packaging settings backed up in $backup"
        } else { [IO.File]::Move($tmp,$ini) }
    } finally { if ([IO.File]::Exists($tmp)) { [IO.File]::Delete($tmp) } }
}

function Get-NXTGamePackage {
    param([string]$Output,[string]$ProjectName,[string]$GameTarget,[string]$Configuration)
    $exeName=if ($Configuration -eq 'Shipping') { "$GameTarget-Win64-Shipping.exe" } else { "$GameTarget.exe" }
    # The launcher in the root is a bootstrapper. Identify the actual game in
    # the correct Binaries/Win64 folder, never a prerequisite or editor binary.
    $files=@(Get-ChildItem -LiteralPath $Output -Recurse -File -Filter '*.exe' | Where-Object {
        $_.Directory.Name -ieq 'Win64' -and $_.Directory.Parent.Name -ieq 'Binaries' -and
        $_.Directory.Parent.Parent.Name -ieq $ProjectName -and
        ($_.Name -ieq $exeName -or $_.Name -ieq "$GameTarget.exe")
    })
    if ($files.Count -ne 1) { throw "Expected one cooked $GameTarget Win64 game executable in $Output. Found $($files.Count)." }
    $binary=$files[0]
    $game=$binary.Directory.Parent.Parent
    $package=$game.Parent.FullName
    $containers=@(Get-ChildItem -LiteralPath (Join-Path $game.FullName 'Content\Paks') -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Length -gt 0 -and $_.Extension -in @('.pak','.utoc') })
    if (!$containers.Count) { throw "No cooked content containers found for $($binary.FullName)." }
    $launcher=$binary.FullName
    foreach ($name in @($ProjectName,$GameTarget)) {
        $stub=Join-Path $package ($name+'.exe')
        if (Test-Path -LiteralPath $stub -PathType Leaf) { $launcher=$stub;break }
    }
    return [pscustomobject]@{Executable=$binary.FullName;Launcher=$launcher;GameRoot=$game.FullName;PackageRoot=$package;ContainerCount=$containers.Count}
}

function Test-NXTGameStartup {
    param($Package,[string]$ProjectName,[string]$GameTarget,[string]$LogDirectory,[int]$TimeoutMinutes=5)
    $nonce=[Guid]::NewGuid().ToString('N')
    $roots=@((Join-Path $Package.GameRoot 'Saved'))
    if ($env:LOCALAPPDATA) {
        foreach ($name in @($ProjectName,$GameTarget)) { $roots+=Join-Path $env:LOCALAPPDATA ($name+'\Saved') }
    }
    $markers=@($roots | Select-Object -Unique | ForEach-Object {Join-Path $_ ('PokemonNXTProbe\'+$nonce+'.ok')})
    foreach ($file in $markers) { if (Test-Path -LiteralPath $file) { throw 'Unexpected pre-existing launch marker.' } }
    $log=Join-Path $LogDirectory 'Win64-Startup'
    $argsText=ConvertTo-UnrealCommandLine @('-unattended','-nosplash','-nosound','-windowed','-ResX=1280','-ResY=720',"-abslog=$log.log")
    # A bare hex switch is intentional. No output path is accepted by the probe.
    $argsText+=" -NXTPackageProbe=$nonce"
    Write-Host "Testing the freshly packaged game through its login screen. The test closes automatically."
    Invoke-CheckedProcess -Executable $Package.Executable -CommandLine $argsText -WorkingDirectory (Split-Path -Parent $Package.Executable) -LogStem $log -TimeoutMinutes $TimeoutMinutes
    foreach ($file in $markers) {
        if ([IO.File]::Exists($file) -and [IO.File]::ReadAllText($file) -ceq $nonce) {
            [IO.File]::Delete($file)
            return
        }
    }
    throw "The packaged game did not confirm PokemonNXTRuntime, its game data and login screen. Do not distribute this build. Inspect $log.* and the package Saved/Logs folder."
}

function Get-NXTUATArguments {
    param([string]$Project,[string]$Output,[string]$GameTarget,[string]$Configuration,[switch]$DedicatedServer)
    $items=@('BuildCookRun',"-project=$Project",'-noP4','-platform=Win64',"-clientconfig=$Configuration",
             '-build','-cook','-stage','-pak','-package','-archive',"-archivedirectory=$Output",'-utf8output','-unattended')
    if ($DedicatedServer) { $items+=@('-server',"-serverconfig=$Configuration",'-noclient') }
    else { $items+=@("-target=$GameTarget",'-prereqs') }
    return $items
}

function Invoke-NXTBuildBatch {
    param([string]$Batch,[string[]]$Arguments,[string]$WorkingDirectory,[string]$LogStem,[int]$TimeoutMinutes)
    if (!(Test-Path -LiteralPath $Batch -PathType Leaf)) { throw "Missing Unreal build script: $Batch" }
    $parts=@($Batch)+$Arguments
    foreach ($part in $parts) {
        if ($part -match '["%!^&|<>\r\n]') { throw "A build path contains a command processor control character: $part" }
    }
    $command='/d /s /c "'+(($parts | ForEach-Object { '"'+$_+'"' }) -join ' ')+'"'
    Invoke-CheckedProcess -Executable (Join-Path $env:SystemRoot 'System32\cmd.exe') -CommandLine $command -WorkingDirectory $WorkingDirectory -LogStem $LogStem -TimeoutMinutes $TimeoutMinutes
}
