#requires -Version 5.1
# Dot-source from the packaging scripts. The success stream contains only the
# selected target name, including when all project files are already current.
function Ensure-NXTGameTarget {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory=$true)][string]$Project,
        [ValidateSet('Development','Shipping')][string]$Configuration='Development'
    )
    Set-StrictMode -Version Latest
    $ErrorActionPreference='Stop'

    function Assert-NXTDirectory([string]$Path) {
        if (Test-Path -LiteralPath $Path) {
            $item=Get-Item -LiteralPath $Path -Force
            if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Cannot use a file or redirected directory for target setup: $Path"
            }
        }
    }
    function Assert-NXTAllowed($Entry,[string[]]$Allow,[string[]]$Deny,[string]$Value) {
        foreach ($key in $Allow) {
            $property=$Entry.PSObject.Properties[$key]
            if ($null -ne $property -and $property.Value -and $Value -notin $property.Value) {
                throw "PokemonNXT excludes $Value in $key. Review the existing .uproject plugin restrictions before packaging."
            }
        }
        foreach ($key in $Deny) {
            $property=$Entry.PSObject.Properties[$key]
            if ($null -ne $property -and $Value -in $property.Value) {
                throw "PokemonNXT excludes $Value in $key. Review the existing .uproject plugin restrictions before packaging."
            }
        }
    }

    $path=(Resolve-Path -LiteralPath $Project).ProviderPath
    $file=Get-Item -LiteralPath $path -Force
    if ($file.PSIsContainer -or $file.Extension -ine '.uproject' -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Expected an existing .uproject file: $Project"
    }
    $root=$file.DirectoryName
    $stem=$file.BaseName
    $source=Join-Path $root 'Source'
    $module=$stem+'GameHost'
    $moduleDir=Join-Path $source $module
    $raw=[IO.File]::ReadAllText($path)
    $jsonArgs=@{}
    if ((Get-Command ConvertFrom-Json).Parameters.ContainsKey('DateKind')) { $jsonArgs.DateKind='String' }
    $data=ConvertFrom-Json -InputObject $raw @jsonArgs
    if ($null -eq $data -or $null -eq $data.PSObject.Properties['FileVersion']) { throw "Invalid Unreal project descriptor: $path" }
    $changed=$false
    $pluginProperty=$data.PSObject.Properties['Plugins']
    $entries=@()
    if ($null -ne $pluginProperty -and $null -ne $pluginProperty.Value) {
        if ($pluginProperty.Value -isnot [array]) { throw 'Expected Plugins to be an array in the .uproject.' }
        $entries=@($pluginProperty.Value)
    }
    $matchesNXT=@($entries | Where-Object { $_.Name -ieq 'PokemonNXT' })
    if ($matchesNXT.Count -gt 1) { throw 'Duplicate PokemonNXT entries in .uproject. Keep a single enabled entry.' }
    if (!$matchesNXT.Count) {
        $entries+=[pscustomobject]@{Name='PokemonNXT';Enabled=$true}
        $data | Add-Member -NotePropertyName Plugins -NotePropertyValue $entries -Force
        $changed=$true
    } else {
        $plugin=$matchesNXT[0]
        $enabled=$plugin.PSObject.Properties['Enabled']
        if ($null -eq $enabled) {
            $plugin | Add-Member -NotePropertyName Enabled -NotePropertyValue $true
            $changed=$true
        } elseif ($enabled.Value -isnot [bool] -or !$enabled.Value) {
            throw 'PokemonNXT is disabled in the .uproject. Enable it before packaging.'
        }
        Assert-NXTAllowed $plugin @('PlatformAllowList','WhitelistPlatforms','SupportedTargetPlatforms') @('PlatformDenyList','BlacklistPlatforms') 'Win64'
        foreach ($key in @('HasExplicitPlatforms','bHasExplicitPlatforms')) {
            $explicit=$plugin.PSObject.Properties[$key]
            if ($null -ne $explicit -and $explicit.Value -and
                (!$plugin.PSObject.Properties['PlatformAllowList'] -or !$plugin.PlatformAllowList)) {
                throw 'PokemonNXT has an empty explicit platform list. Allow Win64 in the .uproject before packaging.'
            }
        }
        foreach ($type in @('Game','Editor')) {
            Assert-NXTAllowed $plugin @('TargetAllowList','WhitelistTargets') @('TargetDenyList','BlacklistTargets') $type
        }
        foreach ($config in @('Development',$Configuration)) {
            Assert-NXTAllowed $plugin @('TargetConfigurationAllowList','WhitelistTargetConfigurations') @('TargetConfigurationDenyList','BlacklistTargetConfigurations') $config
        }
    }

    # The target names match the .uproject. The primary module has a distinct
    # name even when the project, plugin and Editor target share a prefix.
    $templateDir=Join-Path $PSScriptRoot 'Templates/Host'
    $targetTemplate=[IO.File]::ReadAllText((Join-Path $templateDir 'Target.cs.in'))
    $buildTemplate=[IO.File]::ReadAllText((Join-Path $templateDir 'GameHost.Build.cs.in'))
    $primaryTemplate=[IO.File]::ReadAllText((Join-Path $templateDir 'GameHost.cpp.in'))
    $templates=[ordered]@{}
    foreach ($kind in @('Game','Editor')) {
        $targetName=if ($kind -eq 'Game') { $stem } else { $stem+'Editor' }
        $templates[(Join-Path $source ($targetName+'.Target.cs'))]=$targetTemplate.Replace('@TARGET@',$targetName).Replace('@KIND@',$kind).Replace('@MODULE@',$module)
    }
    $templates[(Join-Path $moduleDir ($module+'.Build.cs'))]=$buildTemplate.Replace('@MODULE@',$module)
    $templates[(Join-Path $moduleDir ($module+'.cpp'))]=$primaryTemplate.Replace('@MODULE@',$module).Replace('@PROJECT@',$stem)
    $moduleProperty=$data.PSObject.Properties['Modules']
    $modules=@()
    if ($null -ne $moduleProperty -and $null -ne $moduleProperty.Value) {
        if ($moduleProperty.Value -isnot [array]) { throw 'Expected Modules to be an array in the .uproject.' }
        $modules=@($moduleProperty.Value)
    }
    Assert-NXTDirectory $source
    $sourceFiles=@()
    if ([IO.Directory]::Exists($source)) {
        $sourceFiles=@(Get-ChildItem -LiteralPath $source -Recurse -Force -File |
            Where-Object { $_.Extension -in @('.cs','.cpp','.c','.h','.hpp','.cc','.cxx','.ixx') })
    }
    # Only create missing files for an empty host or a recognisable incomplete
    # run of this generator. Any custom implementation remains user-owned.
    $generate=($modules.Count -eq 0 -or ($modules.Count -eq 1 -and $modules[0].Name -ceq $module -and $modules[0].Type -eq 'Runtime' -and $sourceFiles.Count -gt 0))
    foreach ($item in $sourceFiles) {
        if (!$templates.Contains($item.FullName) -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            [IO.File]::ReadAllText($item.FullName).TrimEnd() -cne $templates[$item.FullName].TrimEnd()) {
            $generate=$false
            break
        }
    }
    if ($generate) {
        if ($stem -notmatch '^[A-Za-z_][A-Za-z0-9_]*$') { throw "The project name '$stem' must be a valid Unreal target identifier to generate C++ targets." }
        Assert-NXTDirectory $moduleDir
        $target=$stem
        if (!$modules.Count) {
            $modules=@([pscustomobject]@{Name=$module;Type='Runtime';LoadingPhase='Default'})
            $data | Add-Member -NotePropertyName Modules -NotePropertyValue $modules -Force
            $changed=$true
        }
    } else {
        # UBT links explicitly enabled Runtime plugins for native Game targets.
        # Do not inject dependencies into a user's Build.cs or replace any rules.
        $games=@()
        foreach ($rule in $sourceFiles) {
            if ($rule.Name -notmatch '\.Target\.cs$') { continue }
            $body=[IO.File]::ReadAllText($rule.FullName) -replace '(?s)/\*.*?\*/|//[^\r\n]*',''
            if ($body -notmatch '\bType\s*=\s*(?:UnrealBuildTool\s*\.\s*)?TargetType\s*\.\s*(Game|Editor)\b') { continue }
            $kind=$Matches[1]
            if ($body -match '\bDisablePlugins\b[^;]*"PokemonNXT"') { throw "PokemonNXT is explicitly disabled in $($rule.FullName). Review that target before packaging." }
            if ($kind -eq 'Game') { $games+=($rule.Name -replace '\.Target\.cs$','') }
        }
        if ($games.Count -ne 1 -or $games[0] -notmatch '^[A-Za-z_][A-Za-z0-9_]*$') {
            throw "Expected one identifiable Game .Target.cs in $source. Found $($games.Count). Existing project source was left intact."
        }
        $target=$games[0]
    }

    $missing=@()
    if ($generate) {
        foreach ($dest in $templates.Keys) {
            if (![IO.File]::Exists($dest)) { $missing+=$dest }
        }
    }
    $intermediate=Join-Path $root 'Intermediate'
    $temporarySource=Join-Path $intermediate 'Source'
    $moveRules=$generate -and (Test-Path -LiteralPath $temporarySource)
    if (!$changed -and !$missing.Count -and !$moveRules) { return $target }
    $saved=Join-Path $root 'Saved'
    $backups=Join-Path $saved 'PokemonNXTGameTarget'
    Assert-NXTDirectory $saved
    Assert-NXTDirectory $backups
    if ($moveRules) {
        Assert-NXTDirectory $intermediate
        Assert-NXTDirectory $temporarySource
    }
    $id=[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ')+'_'+[Guid]::NewGuid().ToString('N')
    $backupDir=Join-Path $backups $id
    $oldRules=Join-Path $backupDir 'TemporaryRules'
    $oldDescriptor=Join-Path $backupDir ($file.Name+'.bak')
    $utf8=New-Object System.Text.UTF8Encoding($false)
    $created=New-Object 'System.Collections.Generic.List[string]'
    $staged=New-Object 'System.Collections.Generic.List[string]'
    $moved=$false
    try {
        [void][IO.Directory]::CreateDirectory($backupDir)
        if ($moveRules) {
            [IO.Directory]::Move($temporarySource,$oldRules)
            $moved=$true
        }
        foreach ($dest in $missing) {
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
            $tmp=$dest+'.'+$id+'.tmp'
            $staged.Add($tmp)
            [IO.File]::WriteAllText($tmp,$templates[$dest],$utf8)
            [IO.File]::Move($tmp,$dest) # Never replace existing custom source.
            $created.Add($dest)
        }
        if ($changed) {
            $tmp=$path+'.'+$id+'.tmp'
            $staged.Add($tmp)
            $serialized=ConvertTo-Json -InputObject $data -Depth 100
            [void](ConvertFrom-Json -InputObject $serialized @jsonArgs)
            [IO.File]::WriteAllText($tmp,$serialized,$utf8)
            if ([IO.File]::ReadAllText($path) -cne $raw) { throw 'The project descriptor changed during setup. Close other project tools and retry.' }
            [IO.File]::Replace($tmp,$path,$oldDescriptor)
        }
    } catch {
        foreach ($dest in $created) {
            if ([IO.File]::Exists($dest) -and [IO.File]::ReadAllText($dest) -ceq $templates[$dest]) { [IO.File]::Delete($dest) }
        }
        if ($moved) {
            if (!(Test-Path -LiteralPath $temporarySource)) { [IO.Directory]::Move($oldRules,$temporarySource) }
            else { Write-Warning "New intermediate source appeared during setup. Original rules are preserved at $oldRules." }
        }
        throw
    } finally {
        foreach ($tmp in $staged) { if ([IO.File]::Exists($tmp)) { [IO.File]::Delete($tmp) } }
    }
    if ($changed -or $moved) { Write-Host "Project target setup backup: $backupDir" }
    return $target
}
