#requires -Version 7.3
param(
    [Parameter(Mandatory)][string]$ScummVM,
    [Parameter(Mandatory)][string]$GameData,
    [Parameter(Mandatory)][ValidateSet(72, 73)][int]$Mode,
    [string]$DllDirectory,
    [string]$OutputDirectory,
    [int]$TimeoutMinutes = 120
)

$ErrorActionPreference = 'Stop'
$executable = (Resolve-Path -LiteralPath $ScummVM).Path
$game = (Resolve-Path -LiteralPath $GameData).Path
$scratch = if ($OutputDirectory) {
    (New-Item -ItemType Directory -Path $OutputDirectory).FullName
} else {
    [IO.Directory]::CreateTempSubdirectory("journeyman3-dialogues-$Mode-").FullName
}
$config = Join-Path $scratch 'scummvm.ini'
$log = Join-Path $scratch 'scummvm.log'
Set-Content -LiteralPath $config -Value '[scummvm]', 'enable_unsupported_game_warning=false', 'vsync=false'

$start = [Diagnostics.ProcessStartInfo]::new($executable)
$start.UseShellExecute = $false
$start.CreateNoWindow = $true
$start.RedirectStandardOutput = $true
$start.RedirectStandardError = $true
$start.WorkingDirectory = $scratch
$start.Environment['SDL_VIDEODRIVER'] = 'dummy'
$start.Environment['SDL_AUDIODRIVER'] = 'dummy'
if ($DllDirectory) {
    $start.Environment['PATH'] = (Resolve-Path -LiteralPath $DllDirectory).Path + ';' + $env:PATH
}
foreach ($arg in @("--config=$config", "--savepath=$scratch", "--logfile=$log", "--path=$game",
                   '--gfx-mode=surfacesdl', "--boot-param=$Mode", '-d1', 'journeyman3')) {
    $start.ArgumentList.Add($arg)
}

$timer = [Diagnostics.Stopwatch]::StartNew()
$process = [Diagnostics.Process]::Start($start)
$stdout = $process.StandardOutput.ReadToEndAsync()
$stderr = $process.StandardError.ReadToEndAsync()
try {
    while (!$process.WaitForExit(4000)) {
        if ($timer.Elapsed.TotalMinutes -ge $TimeoutMinutes) {
            throw "Mode $Mode exceeded $TimeoutMinutes minutes. Log: $log"
        }
        if ((Test-Path -LiteralPath $log) -and (Select-String -Quiet -LiteralPath $log -Pattern "Journeyman 3 test mode ${Mode}:")) {
            throw "ScummVM reported an error in mode $Mode. Log: $log"
        }
    }
    if ($process.ExitCode -ne 0) {
        throw "ScummVM exited with code $($process.ExitCode). Log: $log"
    }
} finally {
    if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $stdout.GetAwaiter().GetResult() | Set-Content -LiteralPath (Join-Path $scratch 'stdout.log')
    $stderr.GetAwaiter().GetResult() | Set-Content -LiteralPath (Join-Path $scratch 'stderr.log')
    $process.Dispose()
}

$route = $Mode - 71
$dialogues = if ($Mode -eq 72) {
    'Atlantis item reply 372', 'El Dorado pickup reply 994', 'village gate reply 687', 'palace reply 735'
} else {
    'El Dorado pickup reply 1007', 'prisoner reply 527', 'village gate reply 688', 'palace reply 736'
}
$checkpoints = @(
    'NIS 1: TDNIS_01.mov, 3133/3133 frames',
    "journey dialogue: route $route $($dialogues[0])",
    "journey dialogue: route $route $($dialogues[1])",
    "journey dialogue: route $route $($dialogues[2])",
    "journey dialogue: route $route $($dialogues[3])",
    'NIS 13: TXNIS_13.mov, 6388/6388 frames',
    'continuous journey: reached the credits from New Game',
    "journey dialogue: route $route finished in 2/1/310 with 3 artifact deliveries",
    'Log closed successfully'
)
$report = Get-Content -LiteralPath $log -Raw
$offset = 0
foreach ($checkpoint in $checkpoints) {
    $position = $report.IndexOf($checkpoint, $offset, [StringComparison]::Ordinal)
    if ($position -lt 0) { throw "Missing or out-of-order checkpoint '$checkpoint'. Log: $log" }
    $offset = $position + $checkpoint.Length
}
if ($report.Contains('continuous journey: restored the hub')) {
    throw "Mode $Mode restored a save. Log: $log"
}
Write-Output "Mode $Mode finished in $([int]$timer.Elapsed.TotalSeconds) seconds. Log: $log"
