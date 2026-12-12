#requires -Version 7.3
param(
    [Parameter(Mandatory)][string]$ScummVM,
    [Parameter(Mandatory)][string]$GameData,
    [string]$DllDirectory,
    [switch]$FullPlaythrough
)

$ErrorActionPreference = 'Stop'
$executable = (Resolve-Path -LiteralPath $ScummVM).Path
$game = (Resolve-Path -LiteralPath $GameData).Path
$scratch = [IO.Directory]::CreateTempSubdirectory('journeyman3-smoke-').FullName
$config = Join-Path $scratch 'scummvm.ini'
$log = Join-Path $scratch 'scummvm.log'
Set-Content -LiteralPath $config -Value '[scummvm]', 'enable_unsupported_game_warning=false'

function Invoke-ScummVM([string[]]$Arguments, [int]$TimeoutMs = 45000) {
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
    foreach ($argument in $Arguments) {
        $start.ArgumentList.Add($argument)
    }
    $process = [Diagnostics.Process]::Start($start)
    try {
        $output = $process.StandardOutput.ReadToEndAsync()
        $errors = $process.StandardError.ReadToEndAsync()
        if (!$process.WaitForExit($TimeoutMs)) {
            $process.Kill($true)
            $process.WaitForExit()
            throw "ScummVM timed out. Log directory: $scratch"
        }
        $result = $output.GetAwaiter().GetResult() + $errors.GetAwaiter().GetResult()
        if ($process.ExitCode -ne 0) {
            throw "ScummVM exited with $($process.ExitCode). Log directory: $scratch`n$result"
        }
        return $result
    } finally {
        $process.Dispose()
    }
}

$base = @("--config=$config", "--path=$game")
$detection = Invoke-ScummVM -Arguments ($base + '--detect')
if ($detection -notmatch 'journeyman3:journeyman3.*GOG/Windows/English') {
    throw "Reference GOG detection missing.`n$detection"
}

$added = Invoke-ScummVM -Arguments ($base + '--add')
$target = [regex]::Match((Get-Content -LiteralPath $config -Raw), '(?m)^\[(journeyman3[^\]]*)\]\r?$')
if (!$target.Success) {
    throw "ScummVM did not configure a target.`n$added"
}

$runtime = Invoke-ScummVM -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=1', '-d1', $target.Groups[1].Value
)
$expected = 'Journeyman 3 GOG check: 25 rooms, 626 nodes, 868 rules, 1713 interactions, 4832 actions, 377 BMP, 873 JPEG'
if (!$runtime.Contains($expected) -and !(Test-Path -LiteralPath $log)) {
    throw "ScummVM did not emit a validation report.`n$runtime"
}
if (!$runtime.Contains($expected) -and !((Get-Content -LiteralPath $log -Raw).Contains($expected))) {
    throw "ScummVM did not reach the engine validation checkpoint. Log directory: $scratch`n$runtime"
}

Write-Output $expected
$soundReport = 'Journeyman 3 sound catalog: 775 resources, 286 ambient entries'
if (!$runtime.Contains($soundReport)) {
    throw "ScummVM did not pass the sound catalog checkpoint. Log directory: $scratch`n$runtime"
}
Write-Output $soundReport
$stopCatalog = 'Journeyman 3 walk stop catalog: 15 rules'
if (!$runtime.Contains($stopCatalog)) {
    throw "ScummVM did not load the original walk stop rules. Log directory: $scratch`n$runtime"
}
Write-Output $stopCatalog
$conversationCatalog = 'Journeyman 3 conversation catalog: 25 actors, 143 menus, 407 options'
if (!$runtime.Contains($conversationCatalog)) {
    throw "ScummVM did not load the original actor dialogue tables. Log directory: $scratch"
}
Write-Output $conversationCatalog
if ($FullPlaythrough) {
    $journey = Invoke-ScummVM -TimeoutMs 7200000 -Arguments @(
        "--config=$config", "--savepath=$scratch", "--logfile=$log",
        '--gfx-mode=surfacesdl', '--boot-param=48', '-d1', $target.Groups[1].Value
    )
    $offset = 0
    foreach ($report in @(
        'Journeyman 3 action 160: RedOrb.mov, 281/281 frames',
        'Journeyman 3 action 161: Presto.mov, 240/240 frames',
        'Journeyman 3 NIS 1: TDNIS_01.mov, 3133/3133 frames',
        'Journeyman 3 continuous journey: delivered the El Dorado artifact from New Game',
        'Journeyman 3 journey checkpoint: saved artifact journey in slot 96',
        'Journeyman 3 continuous journey: delivered the Atlantis artifact from New Game',
        'Journeyman 3 journey checkpoint: saved artifact journey in slot 97',
        'Journeyman 3 Shangri-La artifact check: recovered identity 41, completed option 621 and delivered the artifact',
        'Journeyman 3 closing check: returned to original scene 2/1/310 after the credits',
        'Journeyman 3 continuous journey: reached the credits from New Game'
    )) {
        $found = $journey.IndexOf($report, $offset, [StringComparison]::Ordinal)
        if ($found -lt 0) {
            throw "ScummVM did not pass the continuous playthrough checkpoint '$report'. Log directory: $scratch"
        }
        Write-Output $report
        $offset = $found + $report.Length
    }
    Write-Output "Logs: $scratch"
    return
}
$save = Invoke-ScummVM -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=18', '-d1', $target.Groups[1].Value
)
foreach ($saveReport in @(
    'Journeyman 3 save check: restored camera, identity, inventory and flags at 23/3/15',
    'Journeyman 3 save check: traveled to restored destination 22/3/12'
)) {
    if (!$save.Contains($saveReport)) {
        throw "ScummVM did not restore the saved game state. Log directory: $scratch`n$save"
    }
    Write-Output $saveReport
}
$walkStops = Invoke-ScummVM -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=6', '-d1', $target.Groups[1].Value
)
foreach ($stopReport in @(
    'Journeyman 3 action 68: EA, segments 54-56, range 1199-1255, 39/57 frames, scene 22/4/33',
    'Journeyman 3 action 68: EA, segments 54-56, range 1199-1255, 57/57 frames, scene 22/4/32',
    'Journeyman 3 walk stop check: held mouse, stop at 22/4/33 with no item, continue to 22/4/32 with item 1'
)) {
    if (!$walkStops.Contains($stopReport)) {
        throw "ScummVM did not apply the original item-dependent waypoint stop. Log directory: $scratch`n$walkStops"
    }
    Write-Output $stopReport
}
$roomWalk = Invoke-ScummVM -TimeoutMs 120000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=12', '-d1', $target.Groups[1].Value
)
foreach ($roomWalkReport in @(
    'Journeyman 3 room walk check: original El Dorado routes to 22/4/25 and 22/4/32',
    'Journeyman 3 room entry check: original Shangri-La aliases reached 23/1/2 and 23/3/4',
    'Journeyman 3 room walk check: original Shangri-La route to 23/8/33',
    'Journeyman 3 room ambience check: restored cues 1047 and 1046 at 22/1/1'
)) {
    if (!$roomWalk.Contains($roomWalkReport)) {
        throw "ScummVM did not pass the room transition checkpoint. Log directory: $scratch`n$roomWalk"
    }
    Write-Output $roomWalkReport
}
$ferry = Invoke-ScummVM -TimeoutMs 360000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=7', '-d1', $target.Groups[1].Value
)
$ferryReport = 'Journeyman 3 Atlantis ferry check: obtained and dropped identity 4, reached 21/7/1'
if (!$ferry.Contains($ferryReport)) {
    throw "ScummVM did not pass the Atlantis ferry checkpoint. Log directory: $scratch`n$ferry"
}
Write-Output $ferryReport
$returnTrip = Invoke-ScummVM -TimeoutMs 960000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=21', '-d1', $target.Groups[1].Value
)
foreach ($returnTripReport in @(
    'Journeyman 3 Atlantis return trip: guide and ferry unlocked the city and identity 5',
    'Journeyman 3 Atlantis identity check: captured identity 5, replaced by identity 6 in 21/1/120',
    'Journeyman 3 Atlantis identity use check: left identity 6 in 21/1/112, returned to 21/1/10',
    'Journeyman 3 Atlantis exchange check: original target exchanged identity 26 for identity 8'
)) {
    if (!$returnTrip.Contains($returnTripReport)) {
        throw "ScummVM did not pass the Atlantis return trip checkpoint. Log directory: $scratch`n$returnTrip"
    }
    Write-Output $returnTripReport
}
$identityTest = Invoke-ScummVM -TimeoutMs 300000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=8', '-d1', $target.Groups[1].Value
)
foreach ($identityReport in @(
    'Journeyman 3 Atlantis identity check: captured identity 5, replaced by identity 6 in 21/1/120',
    'Journeyman 3 Atlantis item check: item 2 collected, item 1 shown, options 389 and 390 completed in 21/1/20',
    'Journeyman 3 Atlantis nested dialogue check: item 2, options 359 and 369, unlocked scene 21/1/9',
    'Journeyman 3 action 95: APanim.mov, segment 1007',
    'Journeyman 3 Atlantis identity use check: left identity 6 in 21/1/112, returned to 21/1/10'
)) {
    if (!$identityTest.Contains($identityReport)) {
        throw "ScummVM did not pass the Atlantis checkpoint. Log directory: $scratch`n$identityTest"
    }
    Write-Output $identityReport
}
$exchange = Invoke-ScummVM -TimeoutMs 300000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=15', '-d1', $target.Groups[1].Value
)
foreach ($exchangeReport in @(
    'Journeyman 3 time jump: slot 1, scene 22/1/4',
    'Journeyman 3 time jump: slot 0, scene 21/1/10',
    'Journeyman 3 Atlantis exchange check: captured identity 26 in El Dorado and returned to 21/1/10',
    'Journeyman 3 Atlantis exchange check: original target exchanged identity 26 for identity 8',
    'Journeyman 3 Atlantis identity variants check: captured 11 and 12, transformed 11 into 13'
)) {
    if (!$exchange.Contains($exchangeReport)) {
        throw "ScummVM did not pass the Atlantis identity exchange checkpoint. Log directory: $scratch`n$exchange"
    }
    Write-Output $exchangeReport
}
$disguiseJourney = Invoke-ScummVM -TimeoutMs 1350000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=25', '-d1', $target.Groups[1].Value
)
foreach ($journeyReport in @(
    'Journeyman 3 El Dorado journey check: captured identity 31 in Shangri-La and returned to 22/3/12',
    'Journeyman 3 El Dorado journey check: identity 31 opened the path to 22/4/32, item 10 selected',
    'Journeyman 3 El Dorado dialogue pickup check: original item 14 selected, flag 235 set',
    'Journeyman 3 El Dorado temple check: dialogue clip 846 granted identity 27',
    'Journeyman 3 El Dorado temple check: identity 27 readied the wheels at 22/2/4',
    'Journeyman 3 action 95: EPanim.mov, segment 1046, range 1458-1511, 54/54 frames, skipped=0',
    'Journeyman 3 El Dorado wheels check: secondary combination, flags 236 and 237',
    'Journeyman 3 El Dorado wheels check: door opened by four wheel inputs, scene 22/2/108',
    'Journeyman 3 El Dorado wheels check: acquired identity 16 at 22/1/14',
    'Journeyman 3 El Dorado artifact check: delivered the artifact and stored return scene 22/2/219'
)) {
    if (!$disguiseJourney.Contains($journeyReport)) {
        throw "ScummVM did not pass the Shangri-La to El Dorado checkpoint. Log directory: $scratch`n$disguiseJourney"
    }
    Write-Output $journeyReport
}
$firstArtifactBridge = Invoke-ScummVM -TimeoutMs 1620000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=32', '-d1', $target.Groups[1].Value
)
foreach ($bridgeReport in @(
    'Journeyman 3 Atlantis identity variants check: captured 11 and 12, transformed 11 into 13',
    'Journeyman 3 time selection check: selected Shangri-La with El Dorado also available',
    'Journeyman 3 El Dorado journey check: captured identity 31 in Shangri-La and returned to 22/3/12',
    'Journeyman 3 El Dorado artifact check: delivered the artifact and stored return scene 22/2/219'
)) {
    if (!$firstArtifactBridge.Contains($bridgeReport)) {
        throw "ScummVM did not pass the first artifact bridge checkpoint. Log directory: $scratch`n$firstArtifactBridge"
    }
    Write-Output $bridgeReport
}
$artifact = Invoke-ScummVM -TimeoutMs 360000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=17', '-d1', $target.Groups[1].Value
)
$artifactReport = 'Journeyman 3 El Dorado artifact check: delivered the artifact and stored return scene 22/2/219'
if (!$artifact.Contains($artifactReport)) {
    throw "ScummVM did not pass the El Dorado artifact return checkpoint. Log directory: $scratch`n$artifact"
}
Write-Output $artifactReport
$optionalPickups = Invoke-ScummVM -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=57', '-d1', $target.Groups[1].Value
)
foreach ($item in @(9, 11, 12, 17)) {
    $report = "Journeyman 3 optional pickup check: item $item collected and selected"
    if (!$optionalPickups.Contains($report)) {
        throw "Optional pickup checkpoint missing: $report. Log directory: $scratch"
    }
    Write-Output $report
}

$shangriWheelVariants = Invoke-ScummVM -TimeoutMs 180000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=22', '-d1', $target.Groups[1].Value
)
foreach ($report in @(
    'Journeyman 3 Shangri-La wheels check: all three alternative unlock interactions cleared the jam',
    'Journeyman 3 Shangri-La wheels check: six turns unlocked identity 33'
)) {
    if (!$shangriWheelVariants.Contains($report)) {
        throw "Shangri-La wheel checkpoint missing: $report. Log directory: $scratch"
    }
    Write-Output $report
}

$shangriWheels = Invoke-ScummVM -TimeoutMs 960000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=27', '-d1', $target.Groups[1].Value
)
$wheelMovies = [regex]::Matches($shangriWheels, 'Journeyman 3 wheel movie: STwheels\.mov, audio track (\d+), 73/73 frames')
$wheelTracks = ($wheelMovies | ForEach-Object { $_.Groups[1].Value }) -join ','
$tunnelReport = 'Journeyman 3 Shangri-La tunnel check: reached the wheels from the time travel arrival'
$wheelReport = 'Journeyman 3 Shangri-La wheels check: six turns unlocked identity 33'
$doorReport = 'Journeyman 3 Shangri-La door check: captured identities 33 and 34 and opened the first two doors'
if ($wheelTracks -ne '7,2,1,4,5,3' -or !$shangriWheels.Contains($tunnelReport) -or
    !$shangriWheels.Contains($wheelReport) -or !$shangriWheels.Contains($doorReport)) {
    throw "ScummVM did not pass the Shangri-La wheels checkpoint. Log directory: $scratch`n$shangriWheels"
}
Write-Output $tunnelReport
Write-Output $wheelReport
Write-Output $doorReport
$gateToWheels = Invoke-ScummVM -TimeoutMs 1050000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=46', '-d1', $target.Groups[1].Value
)
if (!$gateToWheels.Contains($wheelReport) -or !$gateToWheels.Contains($doorReport)) {
    throw "ScummVM did not pass the route from the solved tunnel gate through the first two doors. Log directory: $scratch`n$gateToWheels"
}
Write-Output 'Journeyman 3 Shangri-La gate to wheels checkpoint passed'
$shangriGate = Invoke-ScummVM -TimeoutMs 880000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=26', '-d1', $target.Groups[1].Value
)
$tunnelSolutionReport = 'Journeyman 3 Shangri-La tunnel solution: opened the gate from the initial orientations'
$gateReport = 'Journeyman 3 Shangri-La gate check: tunnel rotation unlocked identity 39'
if (!$shangriGate.Contains($tunnelSolutionReport) -or !$shangriGate.Contains($gateReport)) {
    throw "ScummVM did not pass the Shangri-La tunnel gate checkpoint. Log directory: $scratch`n$shangriGate"
}
Write-Output $tunnelSolutionReport
Write-Output $gateReport
$shangriArtifact = Invoke-ScummVM -TimeoutMs 510000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=33', '-d1', $target.Groups[1].Value
)
foreach ($shangriArtifactReport in @(
    'Journeyman 3 Shangri-La door check: used identities 36, 39, 38 and 40 and reached 23/6/20',
    'Journeyman 3 dialogue inventory check: selected the lotus and empty hand in the same conversation',
    'Journeyman 3 Shangri-La artifact check: recovered identity 41, completed option 621 and delivered the artifact'
)) {
    if (!$shangriArtifact.Contains($shangriArtifactReport)) {
        throw "ScummVM did not pass the Shangri-La artifact return checkpoint. Log directory: $scratch`n$shangriArtifact"
    }
    Write-Output $shangriArtifactReport
}
$shangriIdentityCases = @(
    @{ Mode = 47; Reports = @(
        'Journeyman 3 Shangri-La final journey: reached the final puzzle using the identities earned during the route',
        'Journeyman 3 closing check: returned to original scene 2/1/310 after the credits'
    )}
    @{ Mode = 52; Reports = @(
        'Journeyman 3 dialogue inventory check: selected the lotus and empty hand in the same conversation',
        'Journeyman 3 Shangri-La artifact check: recovered identity 41, completed option 621 and delivered the artifact'
    )}
    @{ Mode = 40; Reports = @(
        'Journeyman 3 Shangri-La palace clues: original observations unlocked flags 1667, 1671 and 276',
        'Journeyman 3 village gate: the original conversation opened the village crossing',
        'Journeyman 3 Shangri-La identity check: received identity 35 in conversation and exchanged it for 36'
    )}
    @{ Mode = 37; Reports = @(
        'Journeyman 3 Shangri-La identity check: the tunnel exchange unlocked identity 37 and its exchange for 38'
    )}
    @{ Mode = 43; Reports = @(
        'Journeyman 3 Atlantis released guard: captured identity 19 and returned to the guide'
    )}
    @{ Mode = 42; Reports = @(
        'Journeyman 3 Atlantis canal disguise: exchanged identity 12 for 18 and kept identity 13',
        'Journeyman 3 Shangri-La canal disguise: reached the tunnel using the return saved at 23/3/17',
        'Journeyman 3 Shangri-La identity check: the tunnel exchange unlocked identity 37 and its exchange for 38'
    )}
    @{ Mode = 38; Reports = @(
        'Journeyman 3 movie segment: SPanim.mov ends before scripted frame 240; final visual frame 222',
        'Journeyman 3 Shangri-La identity check: captured identity 19 in Atlantis and exchanged it for 40'
    )}
)
foreach ($identityCase in $shangriIdentityCases) {
    $identityOutput = Invoke-ScummVM -TimeoutMs 840000 -Arguments @(
        "--config=$config", "--savepath=$scratch", "--logfile=$log",
        '--gfx-mode=surfacesdl', "--boot-param=$($identityCase.Mode)", '-d1', $target.Groups[1].Value
    )
    foreach ($report in $identityCase.Reports) {
        if (!$identityOutput.Contains($report)) {
            throw "ScummVM did not pass Shangri-La identity mode $($identityCase.Mode). Log directory: $scratch`n$identityOutput"
        }
        Write-Output $report
    }
}
$arthurClue = Invoke-ScummVM -TimeoutMs 780000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=31', '-d1', $target.Groups[1].Value
)
$arthurClueReport = 'Journeyman 3 Arthur clue check: the dock conversation triggered cue 1234 and unlocked flag 196'
if (!$arthurClue.Contains($arthurClueReport)) {
    throw "ScummVM did not pass the contextual Arthur checkpoint. Log directory: $scratch`n$arthurClue"
}
$rockGateReport = 'Journeyman 3 Atlantis rock gate check: Arthur and the dock guard unlocked the prisoner''s passage'
if (!$arthurClue.Contains($rockGateReport)) {
    throw "ScummVM did not pass the Atlantis rock gate checkpoint. Log directory: $scratch"
}
Write-Output $arthurClueReport
Write-Output $rockGateReport
$atlantisArtifact = Invoke-ScummVM -TimeoutMs 2100000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=39', '-d1', $target.Groups[1].Value
)
foreach ($atlantisArtifactReport in @(
    'Journeyman 3 Atlantis city ferry: returned to the island from 21/1/18',
    'Journeyman 3 Atlantis preliminaries: visited the prisoner and the guard before asking about the weather',
    'Journeyman 3 Atlantis rock gate check: Arthur and the dock guard unlocked the prisoner''s passage',
    'Journeyman 3 Atlantis waterways check: the ferry reached the canal controls and identity 2 drained the water',
    'Journeyman 3 Atlantis rope check: attached the rope by dragging across the panorama',
    'Journeyman 3 Atlantis temple check: the original gate opened the artifact route from the island',
    'Journeyman 3 movie ambience: restored full volume at frame 676 over 20 ticks',
    'Journeyman 3 action 94: AUanim.mov, segment 1007, range 613-898, 286/286 frames, skipped=0',
    'Journeyman 3 Atlantis artifact check: delivered the artifact and stored return scene 21/6/106'
)) {
    if (!$atlantisArtifact.Contains($atlantisArtifactReport)) {
        throw "ScummVM did not pass the Atlantis artifact return checkpoint. Log directory: $scratch`n$atlantisArtifact"
    }
    Write-Output $atlantisArtifactReport
}
$media = Invoke-ScummVM -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=2', '-d1', $target.Groups[1].Value
)
$mediaReport = 'Journeyman 3 media check: 801 AIFF, 190662481 PCM samples, 93 MOV first frames, 1 MOV without video, 1 MOV missing header'
if (!$media.Contains($mediaReport) -or $media.Contains('Unknown Cinepak chunk ID')) {
    throw "ScummVM did not pass the media checkpoint. Log directory: $scratch
$media"
}
Write-Output $mediaReport
$movieRanges = 'Journeyman 3 movie ranges: 1798 with video, 16 audio only, 29 visual ends at file boundary'
if (!$media.Contains($movieRanges)) {
    throw "ScummVM did not reconcile the movie ranges with the original files. Log directory: $scratch`n$media"
}
Write-Output $movieRanges
$combinedArtifacts = Invoke-ScummVM -TimeoutMs 1320000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=35', '-d1', $target.Groups[1].Value
)
foreach ($combinedArtifactReport in @(
    'Journeyman 3 El Dorado artifact check: delivered the artifact and stored return scene 22/2/219',
    'Journeyman 3 Atlantis artifact check: delivered the artifact and stored return scene 21/6/106',
    'Journeyman 3 Shangri-La artifact check: recovered identity 41, completed option 621 and delivered the artifact',
    'Journeyman 3 three artifact check: all three recorded deliveries led to the puzzle without restarting',
    'Journeyman 3 closing rotations: aligned all three shapes through their original hotspots',
    'Journeyman 3 closing check: returned to original scene 2/1/310 after the credits'
)) {
    if (!$combinedArtifacts.Contains($combinedArtifactReport)) {
        throw "ScummVM did not pass the combined artifact and credits checkpoint. Log directory: $scratch`n$combinedArtifacts"
    }
    Write-Output $combinedArtifactReport
}
$closing = Invoke-ScummVM -TimeoutMs 360000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=16', '-d1', $target.Groups[1].Value
)
foreach ($closingReport in @(
    'Journeyman 3 closing overlays: six reversible and three indexed strips',
    'Journeyman 3 NIS 11: TXNIS_11.mov, 1181/1181 frames, 0 caption frames, skipped=0, canceled=0',
    'Journeyman 3 action 64: TXanim.mov, segment 1001, range 0-60, 61/61 frames, skipped=0',
    'Journeyman 3 action 91: TXanim.mov, segment 1002, range 61-366, 306/306 frames, skipped=0',
    'Journeyman 3 closing masks: hotspot rotation and 6 matching combinations out of 1728',
    'Journeyman 3 action 90: TXanim.mov, segment 1003, range 367-428, 61/61 frames, skipped=0',
    'Journeyman 3 NIS 12: TXNIS_12.mov, 2907/2907 frames, 0 caption frames, skipped=0, canceled=0',
    'Journeyman 3 NIS 13: TXNIS_13.mov, 6388/6388 frames, 0 caption frames, skipped=0, canceled=0',
    'Journeyman 3 closing rotations: aligned all three shapes through their original hotspots',
    'Journeyman 3 closing solution: placement hotspot triggered the final scene and credits',
    'Journeyman 3 closing check: returned to original scene 2/1/310 after the credits'
)) {
    if (!$closing.Contains($closingReport)) {
        throw "ScummVM did not pass the closing cinematics checkpoint. Log directory: $scratch`n$closing"
    }
    Write-Output $closingReport
}
$contextCursors = Invoke-ScummVM -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=56', '-d1', $target.Groups[1].Value
)
$cursorReport = 'Journeyman 3 cursor check: loaded 28 images and tested walking, item styles, panning and puzzle rotation'
if (!$contextCursors.Contains($cursorReport)) {
    throw "ScummVM did not pass the contextual cursor checkpoint. Log directory: $scratch"
}
Write-Output $cursorReport
$timeMenuReport = 'Journeyman 3 time menu check: era label and destination list drawn, drag to unavailable destination handled'
if (!$contextCursors.Contains($timeMenuReport)) {
    throw "ScummVM did not pass the time menu visibility checkpoint. Log directory: $scratch"
}
Write-Output $timeMenuReport
$panoramaControlsReport = 'Journeyman 3 panorama controls: dragged over a cursor-only hotspot and turned with the arrow keys'
if (!$contextCursors.Contains($panoramaControlsReport)) {
    throw "ScummVM did not pass the panorama controls checkpoint. Log directory: $scratch"
}
Write-Output $panoramaControlsReport
$dialoguePanelReport = 'Journeyman 3 dialogue panel check: long labels, panel rendering and keyboard scroll to the final option'
if (!$contextCursors.Contains($dialoguePanelReport)) {
    throw "ScummVM did not pass the dialogue panel checkpoint. Log directory: $scratch"
}
Write-Output $dialoguePanelReport
$titleCommands = Invoke-ScummVM -TimeoutMs 180000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=55', '-d1', $target.Groups[1].Value
)
$titleReport = 'Journeyman 3 title menu: original hotspots selected load, options and quit'
if (!$titleCommands.Contains($titleReport)) {
    throw "ScummVM did not pass the title commands checkpoint. Log directory: $scratch`n$titleCommands"
}
Write-Output $titleReport
$informationReport = 'Journeyman 3 information menu: saved state and tested cancel and return to title'
if (!$titleCommands.Contains($informationReport)) {
    throw "ScummVM did not pass the information menu checkpoint. Log directory: $scratch`n$titleCommands"
}
Write-Output $informationReport
foreach ($introReport in @(
    'Journeyman 3 action 160: RedOrb.mov, 281/281 frames',
    'Journeyman 3 action 161: Presto.mov, 240/240 frames',
    'Journeyman 3 NIS 1: TDNIS_01.mov, 3133/3133 frames',
    'Journeyman 3 introduction check: authored startup reached the title with the original cursor visible'
)) {
    if (!$titleCommands.Contains($introReport)) {
        throw "ScummVM did not pass the opening checkpoint '$introReport'. Log directory: $scratch"
    }
    Write-Output $introReport
}
$flybys = Invoke-ScummVM -TimeoutMs 120000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=53', '-d1', $target.Groups[1].Value
)
foreach ($flybyReport in @(
    'Journeyman 3 time fly-through: ED_flyby.mov, 151/151 frames, skipped=0',
    'Journeyman 3 time fly-through: EI_flyby.mov, 151/151 frames, skipped=0',
    'Journeyman 3 time fly-through check: original destroyed and intact films played from the time panel'
)) {
    if (!$flybys.Contains($flybyReport)) {
        throw "ScummVM did not pass the time fly-through checkpoint. Log directory: $scratch`n$flybys"
    }
    Write-Output $flybyReport
}
$arthurOptions = Invoke-ScummVM -TimeoutMs 120000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=54', '-d1', $target.Groups[1].Value
)
$arthurOptionsReport = 'Journeyman 3 Arthur options: notification, automatic comment and saved deferred hint verified'
if (!$arthurOptions.Contains($arthurOptionsReport)) {
    throw "ScummVM did not pass the Arthur options checkpoint. Log directory: $scratch`n$arthurOptions"
}
Write-Output $arthurOptionsReport
$startup = Invoke-ScummVM -TimeoutMs 3900000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=4', '-d1', $target.Groups[1].Value
)
$startupReport = 'Journeyman 3 startup: 4 entries, scene 2/1/50, background 50, 10 overlays, pending action 0'
if (!$startup.Contains($startupReport)) {
    throw "ScummVM did not pass the script startup checkpoint. Log directory: $scratch`n$startup"
}
Write-Output $startupReport
$menuReport = 'Journeyman 3 menu check: cue 1081, hover 3, scene 2/1/1, pending action 0'
if (!$startup.Contains($menuReport)) {
    throw "ScummVM did not pass the menu selection checkpoint. Log directory: $scratch`n$startup"
}
Write-Output $menuReport
$panoramaReport = 'Journeyman 3 panorama check: 1536x768, 640x280 viewport, 4 overlays, 4 light cues'
if (!$startup.Contains($panoramaReport)) {
    throw "ScummVM did not render the first panorama. Log directory: $scratch`n$startup"
}
Write-Output $panoramaReport
$interfaceReport = 'Journeyman 3 interface check: original upper and lower panels, save flag, projected hotspot'
if (!$startup.Contains($interfaceReport)) {
    throw "ScummVM did not pass the panoramic interface checkpoint. Log directory: $scratch`n$startup"
}
Write-Output $interfaceReport
foreach ($report in @(
    'Journeyman 3 pickup: item 20, flag 117, sound 1053, inventory count 2',
    'Journeyman 3 pan check: full rotation, pitch limit, projected click'
)) {
    if (!$startup.Contains($report)) {
        throw "ScummVM did not navigate to and collect the first object. Log directory: $scratch`n$startup"
    }
    Write-Output $report
}
foreach ($nis in @(
    '3: TDNIS_03.mov, 1797/1797 frames, 109 caption frames, skipped=0, canceled=0',
    '4: TDNIS_04.mov, 5099/5099 frames, 139 caption frames, skipped=0, canceled=0'
)) {
    if (!$startup.Contains("Journeyman 3 NIS $nis")) {
        throw "ScummVM did not decode all of $nis. Log directory: $scratch`n$startup"
    }
    Write-Output "Journeyman 3 NIS $nis"
}

foreach ($segment in @(
    '1001, range 0-178, 179/179 frames, skipped=0',
    '1004, range 717-794, 78/78 frames, skipped=0',
    '1002, range 192-600, 409/409 frames, skipped=0',
    '1003, range 625-716, 92/92 frames, skipped=0'
)) {
    $segmentReport = "Journeyman 3 action 89: TDanim.mov, segment $segment"
    if (!$startup.Contains($segmentReport)) {
        throw "ScummVM did not play the scripted animation segment. Log directory: $scratch`n$startup"
    }
    Write-Output $segmentReport
}

foreach ($report in @(
    'Journeyman 3 inventory selection check: original item 20 selected and cleared',
    'Journeyman 3 time jump: slot 0, scene 11/1/9, pitch 0.0, yaw 270.0',
    'Journeyman 3 arrival check: scene 11/1/9, ambient cue 1024, sway and navigation hotspot',
    'Journeyman 3 action 68: AS, segments 9-10, range 400-476, 77/77 frames, scene 11/1/7',
    'Journeyman 3 action 64: ASanim.mov, segment 1006, range 711-785, 75/75 frames, skipped=0',
    'Journeyman 3 walk check: scene 11/1/207, pitch 2.4, yaw 107.8',
    'Journeyman 3 action 66: ASanim.mov, segment 1007, range 786-868, 83/83 frames, skipped=0',
    'Journeyman 3 action 90: ASanim.mov, segment 1012, range 981-1063, 83/83 frames, skipped=0',
    'Journeyman 3 action 64: ASanim.mov, segment 1013, range 1064-1145, 82/82 frames, skipped=0',
    'Journeyman 3 speech: cue 1115, directory D_sounds, clip ASS01.aif',
    'Journeyman 3 Arthur video: Art0.mov, 232/232 frames, skipped=0',
    'Journeyman 3 Arthur video: Art1.mov, 876/876 frames, skipped=0',
    'Journeyman 3 speech: cue 1116, directory D_sounds, clip ASS03L1.aif',
    'Journeyman 3 speech: cue 1117, directory D_sounds, clip ASS03L2.aif',
    'Journeyman 3 speech: cue 1118, directory D_sounds, clip ASS03L3.aif',
    'Journeyman 3 conversation check: four dialogue cues, Arthur activated, scene 11/1/7',
    'Journeyman 3 action 68: AS, segments 11-16, range 477-801, 325/325 frames, scene 11/1/1',
    'Journeyman 3 speech: cue 1119, directory D_sounds, clip ASS04L1.aif',
    'Journeyman 3 speech: cue 1120, directory D_sounds, clip ASS04L2.aif',
    'Journeyman 3 action 89: ASanim.mov, segment 1010, range 1146-1321, 176/176 frames, skipped=0',
    'Journeyman 3 identity capture: identity 0, availability flag 52, active 0',
    'Journeyman 3 identity check: scene 11/1/1, canceled drag and successful capture',
    'Journeyman 3 action 68: AS, segments 1-2, range 0-131, 132/132 frames, scene 11/1/3',
    'Journeyman 3 action 68: AS, segments 3-8, range 132-399, 91/268 frames, scene 11/1/4',
    'Journeyman 3 action 68: AS, segments 4-8, range 223-399, 58/177 frames, scene 11/1/5',
    'Journeyman 3 action 68: AS, segments 5-8, range 281-399, 18/119 frames, scene 11/1/6',
    'Journeyman 3 action 64: ASwalk.mov, segment 17, range 802-820, 19/19 frames, skipped=0',
    'Journeyman 3 action 64: ASwalk.mov, segment 21, range 903-908, 6/6 frames, skipped=0',
    'Journeyman 3 action 67: ASwalk.mov, segment 22, range 909-915, 7/7 frames, skipped=0',
    'Journeyman 3 action 64: ASanim.mov, segment 1005, range 493-710, 218/218 frames, skipped=0',
    'Journeyman 3 disguise use check: identity 0 removed by script, scene 11/1/14',
    'Journeyman 3 action 68: AS, segments 27-28, range 1016-1109, 94/94 frames, scene 11/1/16',
    'Journeyman 3 action 64: ASanim.mov, segment 1001, range 0-103, 104/104 frames, skipped=0',
    'Journeyman 3 action 71: AS, segments 31-34, range 1211-1286, 12/76 frames, scene 11/1/18',
    'Journeyman 3 action 71: AS, segments 35-38, range 1287-1359, 10/72 frames, scene 11/1/17',
    'Journeyman 3 action 64: ASanim.mov, segment 1002, range 104-243, 140/140 frames, skipped=0',
    'Journeyman 3 circular walk check: original forward and reverse segments, scene 11/1/22',
    'Journeyman 3 action 90: ASanim.mov, segment 1011, range 1322-1907, 560/560 frames, skipped=0',
    'Journeyman 3 movie audio tail: 560 visual frames',
    'Journeyman 3 speech: cue 1125, directory D_sounds, clip ASS14L2.aif',
    'Journeyman 3 time arrival: effect 1055, panoramic transition',
    'Journeyman 3 speech: cue 1091, directory D_sounds, clip ANS01.aif',
    'Journeyman 3 Arthur video: Art2.mov, 230/230 frames, skipped=0',
    'Journeyman 3 speech: cue 1092, directory D_sounds, clip ANS02.aif',
    'Journeyman 3 first return check: scene 2/1/100, Arthur debrief completed, return count 1',
    'Journeyman 3 time jump: slot 1, scene 12/1/28, pitch 0.0, yaw 0.0',
    'Journeyman 3 speech: cue 1158, directory D_sounds',
    'Journeyman 3 time selection check: disabled slot 0, selected slot 1, scene 12/1/28',
    'Journeyman 3 speech: cue 1162, directory D_sounds, clip ED_LEVER.aif',
    'Journeyman 3 action 89: EDanim.mov, segment 1001, range 0-24, 25/25 frames, skipped=0',
    'Journeyman 3 action 64: EDanim.mov, segment 1002, range 25-167, 143/143 frames, skipped=0',
    'Journeyman 3 action 64: EDanim.mov, segment 1003, range 168-222, 55/55 frames, skipped=0',
    'Journeyman 3 ambient stinger: cue 1044',
    'Journeyman 3 second identity check: identity 24, scene 12/1/30',
    'Journeyman 3 identity capture: identity 25, availability flag 77, active 25',
    'Journeyman 3 action 64: EDanim.mov, segment 1004, range 242-422, 181/181 frames, skipped=0',
    'Journeyman 3 action 64: EDanim.mov, segment 1005, range 423-754, 332/332 frames, skipped=0',
    'Journeyman 3 El Dorado disguise check: identities 24 and 25 used and removed, scene 12/1/226',
    'Journeyman 3 action 64: EDanim.mov, segment 1006, range 755-1234, 480/480 frames, skipped=0',
    'Journeyman 3 action 89: EDanim.mov, segment 1009, range 1345-1460, 116/116 frames, skipped=0',
    'Journeyman 3 action 90: EDanim.mov, segment 1010, range 1464-1985, 511/511 frames, skipped=0',
    'Journeyman 3 speech: cue 1096, directory D_sounds, clip ANS10.aif',
    'Journeyman 3 speech: cue 1093, directory D_sounds, clip ANS03.aif',
    'Journeyman 3 Arthur video: Art3.mov, 194/194 frames, skipped=0',
    'Journeyman 3 speech: cue 1094, directory D_sounds, clip ANS04.aif',
    'Journeyman 3 second return check: scene 2/1/100, Arthur debrief completed, return count 2',
    'Journeyman 3 time jump: slot 2, scene 13/1/2, pitch 0.0, yaw 310.0',
    'Journeyman 3 lightning check: authored highlight flash at 13/1/2',
    'Journeyman 3 action 64: SAwalk.mov, segment 2, range 26-50, 25/25 frames, skipped=0',
    'Journeyman 3 Shangri-La arrival check: selected slot 2, acquired identities 29 and 30, scene 13/1/1',
    'Journeyman 3 action 89: SAanim.mov, segment 1001, range 0-95, 96/96 frames, skipped=0',
    'Journeyman 3 action 64: SAanim.mov, segment 1002, range 96-266, 171/171 frames, skipped=0',
    'Journeyman 3 action 89: SAanim.mov, segment 1005, range 509-576, 68/68 frames, skipped=0',
    'Journeyman 3 action 64: SAanim.mov, segment 1006, range 577-641, 65/65 frames, skipped=0',
    'Journeyman 3 Shangri-La passages check: identities 29 and 30 used, scene 13/1/15',
    'Journeyman 3 action 90: SAanim.mov, segment 1008, range 695-805, 111/111 frames, skipped=0',
    'Journeyman 3 movie alternate audio: track 2',
    'Journeyman 3 action 90: SAanim.mov, segment 1009, range 806-1414, 534/534 frames, skipped=0',
    'Journeyman 3 speech: cue 1095, directory D_sounds, clip ANS05.aif',
    'Journeyman 3 Arthur video: Art4.mov, 352/352 frames, skipped=0',
    'Journeyman 3 time departure: effect 1055, panoramic transition',
    'Journeyman 3 NIS 7: TDNIS_07.mov, 7399/7399 frames',
    'Journeyman 3 third return check: scene 2/1/101, Arthur debrief and NIS 7 completed, return count 3',
    'Journeyman 3 time jump: slot 0, scene 21/3/7, pitch 0.0, yaw 90.0',
    'Journeyman 3 directional ambience check: cue 1010, stereo gains 255 and 237',
    'Journeyman 3 identity capture: identity 1, availability flag 53, active 1',
    'Journeyman 3 Atlantis revisit check: lookout condition and identity 1 used, scene 21/3/103',
    'Journeyman 3 action 69: AT, segments 14-16, range 419-486, 23/68 frames, scene 21/3/102',
    'Journeyman 3 action 69: AT, segments 15-16, range 442-486, 45/45 frames, scene 21/3/105',
    'Journeyman 3 action 64: ATanim.mov, segment 1105, range 32-137, 106/106 frames, skipped=0',
    'Journeyman 3 action 69: AD, segments 5-6, range 292-368, 77/77 frames, scene 21/2/9',
    'Journeyman 3 pickup: item 7, flag 104, sound 1053',
    'Journeyman 3 Atlantis harbor check: original item 7 acquired in 21/2/9',
    'Journeyman 3 Atlantis ferry check: obtained and dropped identity 4, reached 21/7/1',
    'Journeyman 3 continuous journey: reached the Atlantis ferry destination from New Game',
    'Journeyman 3 continuous journey: captured identity 8 from New Game'
)) {
    if (!$startup.Contains($report)) {
        throw "ScummVM did not complete the scripted route after the first time jump. Log directory: $scratch`n$startup"
    }
    Write-Output $report
}

$audioTail = [regex]::Match($startup, 'Journeyman 3 movie audio tail: 560 visual frames, (\d+) ms playback')
if (!$audioTail.Success -or [int]$audioTail.Groups[1].Value -lt 38500) {
    throw "ScummVM did not play the authored audio after the final video sample. Log directory: $scratch`n$startup"
}

$ferryStart = $startup.IndexOf('Journeyman 3 continuous journey: reached the Atlantis ferry destination from New Game')
$openingJourney = $startup.Substring(0, $ferryStart)
$panelDepartures = [regex]::Matches($openingJourney, 'Journeyman 3 time departure: effect 1055, panoramic transition, \d+ frames, white departure')
if ($panelDepartures.Count -ne 4) {
    throw "ScummVM did not animate the four scripted and panel time jumps. Log directory: $scratch"
}

$movies = Invoke-ScummVM -TimeoutMs 60000 -Arguments @(
    "--config=$config", "--savepath=$scratch", "--logfile=$log",
    '--gfx-mode=surfacesdl', '--boot-param=3', '-d1', $target.Groups[1].Value
)
foreach ($movie in @('160: RedOrb.mov, 281/281 frames', '161: Presto.mov, 240/240 frames')) {
    $match = [regex]::Match($movies, [regex]::Escape("Journeyman 3 action $movie") + ', (\d+) ms, skipped=0, canceled=0')
    if (!$match.Success -or [int]$match.Groups[1].Value -lt 13500) {
        throw "ScummVM did not complete $movie. Log directory: $scratch`n$movies"
    }
    Write-Output $match.Value
}
Write-Output "Logs: $scratch"
