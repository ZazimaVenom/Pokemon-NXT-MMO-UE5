#requires -Version 5.1
# Parser-independent assertions for the actual helper used by both scripts.
# Run in Windows PowerShell 5.1 or PowerShell 7; no Unreal install is required.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')
$cases=@(
    @('C:\NXT Project (Test)\Game.uproject','"C:\NXT Project (Test)\Game.uproject"'),
    @('-ExecCmds=Automation RunTest PokemonNXT;Quit','-ExecCmds="Automation RunTest PokemonNXT;Quit"'),
    @('-Report=C:\NXT Project\Saved\setup.json','-Report="C:\NXT Project\Saved\setup.json"'),
    @('-ReportExportPath=C:\NXT (A,B)\Saved\Report','-ReportExportPath="C:\NXT (A,B)\Saved\Report"'),
    @('-AbsLog=C:\NXT Project\Saved\import.log','-AbsLog="C:\NXT Project\Saved\import.log"'),
    @('-run=NXTSetup','-run="NXTSetup"'),
    @('-unattended','-unattended'),
    @('-Key=','-Key=""'),
    @('-Key=C:\Trailing Folder\','-Key="C:\Trailing Folder\"')
)
foreach($case in $cases) {
    $actual=ConvertTo-UnrealArgument $case[0]
    if($actual -cne $case[1]) { throw "Unreal quoting mismatch: expected [$($case[1])], got [$actual]" }
}
foreach($invalid in @('-Key="literal"',"-Key=line`nnext","-Key=line`rnext",('-Key=zero'+[char]0))) {
    $rejected=$false
    try { $null=ConvertTo-UnrealArgument $invalid } catch { $rejected=$true }
    if(!$rejected) { throw 'A quote/NUL/newline argument was accepted.' }
}
$combined=ConvertTo-UnrealCommandLine @('C:\NXT Project\Game.uproject','-unattended','-ExecCmds=Automation RunTest PokemonNXT;Quit')
if($combined -cne '"C:\NXT Project\Game.uproject" -unattended -ExecCmds="Automation RunTest PokemonNXT;Quit"') { throw 'Combined Unreal argument order or quoting changed.' }
Write-Host 'PASS: 14 Unreal command-line construction checks. This does not execute Unreal or FParse.'
