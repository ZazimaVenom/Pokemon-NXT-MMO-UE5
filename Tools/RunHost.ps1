#requires -Version 5.1
<# Launch a packaged native host/client executable and restart only on the
   administrator's explicit exit code 75. No firewall or account changes. #>
[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][string]$Executable,
 [Parameter(ValueFromRemainingArguments=$true)][string[]]$GameArguments
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT){throw 'This launcher requires Windows.'}
$game=(Resolve-Path -LiteralPath $Executable).ProviderPath
if([IO.Path]::GetExtension($game) -ine '.exe'){throw 'Select the packaged native game or server executable.'}
. (Join-Path $PSScriptRoot 'UnrealCommandLine.ps1')
# Explicitly wait for both GUI clients and console server executables. Inherit
# the terminal so one-time admin passwords never need redirected log output.
do {
 $info=New-Object Diagnostics.ProcessStartInfo
 $info.FileName=$game
 $info.Arguments=ConvertTo-UnrealCommandLine $GameArguments
 $info.WorkingDirectory=Split-Path -Parent $game
 $info.UseShellExecute=$false
 $info.CreateNoWindow=$false
 $process=New-Object Diagnostics.Process
 $process.StartInfo=$info
 try {
  if(-not $process.Start()){throw 'The packaged host could not be started.'}
  $process.WaitForExit()
  $result=$process.ExitCode
 } finally {$process.Dispose()}
 if($result -eq 75){Write-Host 'The local administrator requested a clean restart.'}
} while($result -eq 75)
exit $result
