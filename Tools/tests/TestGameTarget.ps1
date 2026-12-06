#requires -Version 5.1
# Local, offline fixtures. No engine executables or real project files are used.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path (Split-Path -Parent $PSScriptRoot) 'EnsureGameTarget.ps1')
$work=Join-Path ([IO.Path]::GetTempPath()) ('NXT target tests '+[Guid]::NewGuid().ToString('N'))
function Put([string]$Path,[string]$Text) {
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
    [IO.File]::WriteAllText($Path,$Text,(New-Object System.Text.UTF8Encoding($false)))
}
function Check([bool]$Pass,[string]$Message) { if (!$Pass) { throw $Message } }
function Reject([string]$Path,[string]$Reason) {
    $before=[IO.File]::ReadAllText($Path)
    $caught=$false
    try { [void](Ensure-NXTGameTarget -Project $Path -Configuration Shipping) }
    catch {
        if ($_.Exception.Message -notmatch $Reason) { throw }
        $caught=$true
    }
    Check $caught ('Expected target setup to reject '+$Path)
    Check ([IO.File]::ReadAllText($Path) -ceq $before) 'Rejected descriptor was modified.'
}
try {
    $root=Join-Path $work 'Project (one)'
    $p=Join-Path $root 'PokemonNXT.uproject'
    $descriptor='{"FileVersion":3,"EngineAssociation":"5.8","Category":"\u00c9meraude","Custom":{"Keep":[1,"test",false,{"Mode":"native"}]},"Plugins":[{"Name":"Synthesis","Enabled":true}]}'
    Put $p $descriptor
    $temp=Join-Path $root 'Intermediate/Source/PokemonNXT.Target.cs'
    Put $temp 'old target'
    $result=@(Ensure-NXTGameTarget -Project $p -Configuration Shipping)
    Check ($result.Count -eq 1 -and $result[0] -ceq 'PokemonNXT') 'Expected a single target string.'
    $hostFiles=@('Source/PokemonNXT.Target.cs','Source/PokemonNXTEditor.Target.cs','Source/PokemonNXTGameHost/PokemonNXTGameHost.Build.cs','Source/PokemonNXTGameHost/PokemonNXTGameHost.cpp')
    foreach ($relative in $hostFiles) { Check ([IO.File]::Exists((Join-Path $root $relative))) ('Missing '+$relative) }
    foreach ($relative in $hostFiles) {
        Check ([IO.File]::ReadAllText((Join-Path $root $relative)) -notmatch '@[A-Z]+@') 'Unexpanded source template variable.'
    }
    Check ([IO.File]::ReadAllText((Join-Path $root $hostFiles[3])).Contains('#include "CoreMinimal.h"')) 'Missing host include.'
    Check ([IO.File]::ReadAllText((Join-Path $root $hostFiles[0])).Contains('public class PokemonNXTTarget : TargetRules')) 'Invalid game target class.'
    Check ([IO.File]::ReadAllText((Join-Path $root $hostFiles[1])).Contains('public class PokemonNXTEditorTarget : TargetRules')) 'Invalid editor target class.'
    Check ([IO.File]::ReadAllText((Join-Path $root $hostFiles[2])).Contains('"PokemonNXTRuntime"')) 'Missing plugin dependency.'
    Check ([IO.File]::ReadAllText((Join-Path $root $hostFiles[3])).Contains('PokemonNXTGameHost, "PokemonNXT"')) 'Wrong host name.'
    $updated=[IO.File]::ReadAllText($p)
    $json=ConvertFrom-Json -InputObject $updated
    Check ($json.Custom.Keep[3].Mode -ceq 'native' -and $json.Category[0] -eq [char]201 -and $json.Plugins.Count -eq 2 -and $json.Plugins[1].Enabled) 'Lost descriptor data.'
    Check ($json.Modules[0].Name -ceq 'PokemonNXTGameHost') 'Wrong primary module.'
    $backup=@(Get-ChildItem -LiteralPath (Join-Path $root 'Saved/PokemonNXTGameTarget') -Directory)
    Check ($backup.Count -eq 1 -and [IO.File]::ReadAllText((Join-Path $backup[0].FullName 'PokemonNXT.uproject.bak')) -ceq $descriptor) 'Incorrect descriptor backup.'
    Check (![IO.File]::Exists($temp) -and [IO.File]::ReadAllText((Join-Path $backup[0].FullName 'TemporaryRules/PokemonNXT.Target.cs')) -ceq 'old target') 'Temporary source was not moved.'
    Check ((Ensure-NXTGameTarget -Project $p) -ceq 'PokemonNXT') 'Rerun target changed.'
    Check ([IO.File]::ReadAllText($p) -ceq $updated -and @(Get-ChildItem -LiteralPath $backup[0].Parent.FullName -Directory).Count -eq 1) 'Rerun changed a complete host.'
    [IO.File]::Delete((Join-Path $root $hostFiles[2]))
    [void](Ensure-NXTGameTarget -Project $p)
    Check ([IO.File]::Exists((Join-Path $root $hostFiles[2]))) 'Did not recover a missing generated file.'

    $native=Join-Path $work 'Native'
    $p=Join-Path $native 'Other.uproject'
    Put $p '{"FileVersion":3,"Modules":[{"Name":"MyNativeProject","Type":"Runtime"}],"Plugins":[{"Name":"PokemonNXT","Optional":false,"TargetAllowList":["Game","Editor"]}]}'
    $custom=Join-Path $native 'Source/Custom.Target.cs'
    $body='public class CustomTarget : TargetRules { /* Type=TargetType.Editor; */ public CustomTarget(TargetInfo t) : base(t){Type = TargetType.Game;} }'
    Put $custom $body
    Put (Join-Path $native 'Source/OtherEditor.Target.cs') 'Type = TargetType.Editor;'
    Put (Join-Path $native 'Source/OtherServer.Target.cs') 'Type = TargetType.Server;'
    Check ((Ensure-NXTGameTarget -Project $p) -ceq 'Custom') 'Custom game target was not respected.'
    Check ([IO.File]::ReadAllText($custom) -ceq $body -and ![IO.Directory]::Exists((Join-Path $native 'Source/OtherGameHost'))) 'Native code was modified.'
    $json=ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($p))
    Check ($json.Plugins[0].Enabled -and !$json.Plugins[0].Optional -and $json.Plugins[0].TargetAllowList.Count -eq 2) 'Plugin metadata lost.'
    Put (Join-Path $native 'Source/Another.Target.cs') 'Type=TargetType.Game;'
    Reject $p 'one identifiable'
    [IO.File]::Delete((Join-Path $native 'Source/Another.Target.cs'))
    Put $custom 'Type=TargetType.Game; DisablePlugins.Add("PokemonNXT");'
    Reject $p 'explicitly disabled'

    $bad=Join-Path $work 'Invalid/Bad.uproject'
    foreach ($condition in @('"Enabled":false','"Enabled":true,"TargetAllowList":["Editor"]','"Enabled":true,"PlatformDenyList":["Win64"]','"Enabled":true,"TargetConfigurationDenyList":["Shipping"]','"Enabled":true,"HasExplicitPlatforms":true,"PlatformAllowList":[]')) {
        Put $bad ('{"FileVersion":3,"Plugins":[{"Name":"PokemonNXT",'+$condition+'}]}')
        Reject $bad 'disabled|excludes|empty explicit'
    }
    Put $bad '{"FileVersion":3,"Plugins":[],"Modules":[]}'
    Put (Join-Path $work 'Invalid/Source/BadGameHost/BadGameHost.cpp') 'custom file'
    Reject $bad 'one identifiable'

    # Force the last generated file's atomic rename to fail. Earlier generated
    # files must roll back, leaving the prior temporary target and descriptor.
    $failed=Join-Path $work 'Failed'
    $p=Join-Path $failed 'PokemonNXT.uproject'
    Put $p $descriptor
    Put (Join-Path $failed 'Intermediate/Source/Old.Target.cs') 'temporary'
    [void][IO.Directory]::CreateDirectory((Join-Path $failed $hostFiles[3]))
    Reject $p 'Move|already exists|directory|denied'
    Check ([IO.File]::ReadAllText((Join-Path $failed 'Intermediate/Source/Old.Target.cs')) -ceq 'temporary') 'Failed conversion did not restore temporary source.'
    foreach ($relative in $hostFiles) { Check (![IO.File]::Exists((Join-Path $failed $relative))) 'Incomplete generation left a partial target.' }
    Write-Host 'PASS - target generation, descriptor/temporary source backups, reruns, custom source, restrictions and rollback.'
} finally {
    if ([IO.Directory]::Exists($work)) { [IO.Directory]::Delete($work,$true) }
}
