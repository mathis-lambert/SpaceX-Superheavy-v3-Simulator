# Monte Carlo return campaign: seeded parameter dispersions on one scenario.
# Each run is a headless physical flight; the summary reports capture rate and
# the distribution of key margins. A rate gate is optional and explicit.
param(
    [ValidateRange(1,2000)][int]$Runs=50,
    [ValidateRange(1,1000000)][int]$FirstSeed=1,
    [ValidateSet('Nominal','Crosswind','Offset')][string]$Scenario='Nominal',
    [ValidateRange(1,16)][int]$Parallel=3,
    [ValidateRange(0,1)][double]$MinimumSuccessRate=0,
    [ValidateRange(60,7200)][int]$RunTimeoutSeconds=900,
    [string]$EngineRoot='D:/Engines/UE_5.8',
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Prefix='Dispersion'
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$saved=Join-Path $root 'Saved/Recovery'
$engine=Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$null=New-Item -ItemType Directory -Force -Path $saved
. (Join-Path $root 'Tests/Shared/validation_evidence.ps1')
Write-RecoveryBuildEvidence -Root $root -Destination "$saved/$Prefix-source.json" -EngineRoot $EngineRoot
$started=Get-Date
$seeds=$FirstSeed..($FirstSeed+$Runs-1)
$running=[System.Collections.Generic.List[System.Diagnostics.Process]]::new()
function Update-RunningFlights([int]$Limit){
    # Only live flights are kept; a flight past the wall-clock limit is killed and
    # later reported as a run without a fresh report.
    while($running.Count -ge $Limit){
        Start-Sleep -Milliseconds 250
        foreach($p in @($running)){ if(!$p.HasExited -and ((Get-Date)-$p.StartTime).TotalSeconds -gt $RunTimeoutSeconds){ $p.Kill($true) } }
        [void]$running.RemoveAll([Predicate[System.Diagnostics.Process]]{ param($p) $p.HasExited })
    }
}
foreach($seed in $seeds){
    Update-RunningFlights $Parallel
    $name="${Prefix}_${Scenario}_$seed"
    $arguments=@("`"$root/SuperHeavySim.uproject`"",'/Game/Starbase/Maps/L_RecoveryLab','-game','-nullrhi','-unattended','-UseFixedTimeStep','-FPS=60',
        '-RecoveryAutoExit','-RecoveryPhysicsAudit',"-RecoveryScenario=$Scenario","-RecoveryDispersionSeed=$seed","-RecoveryReportName=$name",
        '-nosplash','-DisablePython','-SCCProvider=None',"-abslog=`"$saved/$name.log`"")
    $running.Add((Start-Process -FilePath $engine -ArgumentList $arguments -PassThru -WindowStyle Hidden))
}
Update-RunningFlights 1
$reports=foreach($seed in $seeds){
    $file=Join-Path $saved "${Prefix}_${Scenario}_$seed.json"
    if(!(Test-Path $file) -or (Get-Item $file).LastWriteTime -lt $started){
        [pscustomobject]@{seed=$seed;success=$false;reason='No fresh report'}
    } else {
        $r=Get-Content -Raw $file | ConvertFrom-Json
        # Same capture acceptance as the return matrix, apart from solver-cadence checks.
        $accepted=$r.success -and $r.dispersion_seed -eq $seed -and (Test-RecoveryGentleContact -Report $r) -and
            (Test-RecoveryFrontApproach -Report $r) -and $r.structural_contacts -eq 0 -and
            $r.tower_broken_rail_mask -eq 0 -and $r.tower_broken_hinge_mask -eq 0
        [pscustomobject]@{seed=$seed;success=[bool]$accepted;reason=$r.reason;
            capture_error_m=$r.capture_error_m;propellant_remaining_kg=$r.propellant_remaining_kg;return_max_q_pa=$r.return_max_q_pa;
            ascent_max_q_pa=$r.ascent_max_q_pa;navigation_peak_position_error_m=$r.navigation_peak_position_error_m;
            landing_ignition_altitude_m=$r.landing_ignition_altitude_m;alternate_recovery=$r.alternate_recovery;water_contact=$r.water_contact;
            wind_x_mps=$r.dispersion_wind_x_mps;wind_y_mps=$r.dispersion_wind_y_mps;dry_mass_scale=$r.dispersion_dry_mass_scale;
            thrust_scale=$r.dispersion_thrust_scale;drag_scale=$r.dispersion_drag_scale}
    }
}
function Get-Percentiles([object[]]$Values){
    $Values=@($Values | Where-Object { $null -ne $_ } | ForEach-Object { [double]$_ })
    if($Values.Count -eq 0){return $null}
    $sorted=$Values | Sort-Object
    $at={param($p) $sorted[[math]::Min($sorted.Count-1,[math]::Floor($p*($sorted.Count-1)+0.5))]}
    [ordered]@{min=$sorted[0];p05=(& $at .05);p50=(& $at .5);p95=(& $at .95);max=$sorted[-1]}
}
$captured=@($reports | Where-Object success)
$rate=$captured.Count/[double]$Runs
$summary=[ordered]@{
    scenario=$Scenario;runs=$Runs;first_seed=$FirstSeed;captured=$captured.Count;success_rate=$rate
    capture_error_m=Get-Percentiles @($captured.capture_error_m)
    propellant_remaining_kg=Get-Percentiles @($captured.propellant_remaining_kg)
    return_max_q_pa=Get-Percentiles @($captured.return_max_q_pa)
    navigation_peak_position_error_m=Get-Percentiles @($captured.navigation_peak_position_error_m)
    failures=@($reports | Where-Object { !$_.success } | Select-Object seed,reason,alternate_recovery,water_contact,wind_x_mps,wind_y_mps,dry_mass_scale,thrust_scale,drag_scale)
    runs_detail=$reports
}
$summary | ConvertTo-Json -Depth 5 | Set-Content -Encoding utf8 "$saved/$Prefix-$Scenario-campaign.json"
Write-Host ("{0} {1}: {2}/{3} captured ({4:P1})" -f $Prefix,$Scenario,$captured.Count,$Runs,$rate)
foreach($f in $summary.failures){ Write-Host ("  seed {0}: {1}" -f $f.seed,$f.reason) }
if($rate -lt $MinimumSuccessRate){ throw ("Capture rate {0:P1} is below {1:P1}" -f $rate,$MinimumSuccessRate) }
