#requires -Version 7.3
param(
    [Parameter(Mandatory)][string]$ScummVM,
    [Parameter(Mandatory)][string]$GameData,
    [string]$DllDirectory
)

$ErrorActionPreference = 'Stop'
$executable = (Resolve-Path -LiteralPath $ScummVM).Path
$game = (Resolve-Path -LiteralPath $GameData).Path
if ($DllDirectory) {
    $DllDirectory = (Resolve-Path -LiteralPath $DllDirectory).Path
}
$scratch = [IO.Directory]::CreateTempSubdirectory('journeyman3-archive-startup-').FullName
$config = Join-Path $scratch 'scummvm.ini'
Set-Content -LiteralPath $config -Value '[scummvm]', 'enable_unsupported_game_warning=false'
Copy-Item -LiteralPath (Join-Path $game 'Legacy.exe'), (Join-Path $game 'graph.arc') -Destination $scratch

function Assert-ArchiveDiagnostic([string]$Label, [string]$Message) {
    $log = Join-Path $scratch "$Label.log"
    $start = [Diagnostics.ProcessStartInfo]::new($executable)
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.WorkingDirectory = $scratch
    $start.Environment['SDL_VIDEODRIVER'] = 'dummy'
    $start.Environment['SDL_AUDIODRIVER'] = 'dummy'
    if ($DllDirectory) {
        $start.Environment['PATH'] = "$DllDirectory;$env:PATH"
    }
    foreach ($arg in @("--config=$config", "--logfile=$log", "--path=$scratch", '--gfx-mode=surfacesdl', 'journeyman3')) {
        $start.ArgumentList.Add($arg)
    }
    $process = [Diagnostics.Process]::Start($start)
    try {
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        $pattern = "Journeyman 3: $Message .*J3data[/\\]TDnodes\.arc"
        while ($deadline.Elapsed.TotalSeconds -lt 30) {
            if ((Test-Path -LiteralPath $log) -and (Select-String -Quiet -LiteralPath $log -Pattern $pattern)) {
                Write-Output "$Message (J3data/TDnodes.arc)"
                return
            }
            if ($process.HasExited) { break }
            Start-Sleep -Milliseconds 100
        }
        throw "Expected diagnostic for $Label archive. Log directory: $scratch"
    } finally {
        # A normal launch can wait for the user to dismiss the error dialog.
        if (!$process.HasExited) {
            $process.Kill($true)
            $process.WaitForExit()
        }
        $process.Dispose()
    }
}

Assert-ArchiveDiagnostic 'missing' 'Game data not found'
$data = New-Item -ItemType Directory -Path (Join-Path $scratch 'J3data')
[IO.File]::WriteAllBytes((Join-Path $data.FullName 'TDnodes.arc'), [byte[]](1, 0, 0, 0))
Assert-ArchiveDiagnostic 'truncated' 'Reading data failed'
Write-Output "Logs: $scratch"
