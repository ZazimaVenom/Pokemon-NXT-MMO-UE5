#requires -Version 5.1
# Unreal reads the original Windows command line with FParse. Quote the value
# after '=' rather than applying CRT whole-argument quoting. This file defines
# helpers only; dot-sourcing it never runs the editor or changes project files.
function ConvertTo-UnrealArgument([AllowEmptyString()][string]$Value) {
    if ($Value.IndexOf([char]0) -ge 0 -or $Value -match '["\r\n]') {
        throw 'Unreal arguments cannot contain a literal double quote, NUL, or newline.'
    }
    if ($Value -match '^(-{1,2}[A-Za-z][A-Za-z0-9_.]*)=(.*)$') {
        return $Matches[1] + '="' + $Matches[2] + '"'
    }
    if ($Value -match '^-[A-Za-z][A-Za-z0-9_.]*$') { return $Value }
    return '"' + $Value + '"'
}
function ConvertTo-UnrealCommandLine([string[]]$Arguments) {
    return ($Arguments | ForEach-Object { ConvertTo-UnrealArgument $_ }) -join ' '
}

function Invoke-CheckedProcess {
    param([string]$Executable, [string]$CommandLine, [string]$WorkingDirectory,
          [string]$LogStem, [int]$TimeoutMinutes)
    $info = New-Object System.Diagnostics.ProcessStartInfo
    $info.FileName = $Executable
    $info.Arguments = $CommandLine
    $info.WorkingDirectory = $WorkingDirectory
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $info
    $timedOut = $false
    try {
        if (-not $process.Start()) { throw "Could not start $Executable" }
        # Drain both streams concurrently; a full stderr pipe must not deadlock a build.
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        $timer = [Diagnostics.Stopwatch]::StartNew()
        $nextStatus = 30
        while (-not $process.WaitForExit(1000)) {
            if ($timer.Elapsed.TotalMinutes -ge $TimeoutMinutes) {
                $timedOut = $true
                # Only this invocation's process tree is terminated.
                & (Join-Path $env:SystemRoot 'System32\taskkill.exe') /PID $process.Id /T /F | Out-Null
                if (-not $process.WaitForExit(10000)) { $process.Kill(); $process.WaitForExit() }
                break
            }
            if ($timer.Elapsed.TotalSeconds -ge $nextStatus) {
                Write-Host ("Still running {0}: {1:N0} seconds" -f [IO.Path]::GetFileName($Executable), $timer.Elapsed.TotalSeconds)
                $nextStatus += 30
            }
        }
        $process.WaitForExit()
        [IO.File]::WriteAllText($LogStem + '.stdout.log', $stdout.GetAwaiter().GetResult())
        [IO.File]::WriteAllText($LogStem + '.stderr.log', $stderr.GetAwaiter().GetResult())
        if ($timedOut) { throw "Process timed out after $TimeoutMinutes minutes. Logs: $LogStem.*.log" }
        if ($process.ExitCode -ne 0) { throw "Process failed with exit code $($process.ExitCode). Logs: $LogStem.*.log" }
    } finally {
        $process.Dispose()
    }
}

