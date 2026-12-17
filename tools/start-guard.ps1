<#
Arm the overnight watchdog in its own detached process.

  powershell -NoProfile -ExecutionPolicy Bypass -File tools/start-guard.ps1 `
      -RunnerPid 56740 -Day 2026-12-14

The guard reads the runner log and phase logs only. It never opens COM28 and
never calls the node. It writes its own log at
docs\testruns\<Day>-overnight-guard.log and finalizes the report only when the
runner is gone, a phase is past its deadline with no new evidence for the stall
window (20 min by default), or the finish-by time arrives.
#>
param(
    [Parameter(Mandatory = $true)][int]$RunnerPid,
    [string]$Day = "2026-12-14",
    [string]$PhaseDir = "docs\testruns",
    [string]$Python = "python",
    [int]$Poll = 60,
    [string]$FinishBy = "07:55"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSCommandPath)
$dir = Join-Path $root $PhaseDir
$log = Join-Path $dir "$Day-overnight.log"
$report = Join-Path $dir "$Day-overnight-report.md"
$out = Join-Path $dir "$Day-overnight-guard.log"
$stdout = Join-Path $dir "$Day-overnight-guard-stdout.log"
$stderr = Join-Path $dir "$Day-overnight-guard-stderr.log"
$argList = @("tools/overnight_guard.py", "--pid", $RunnerPid, "--log", $log,
             "--report", $report, "--phase-dir", $dir, "--day", $Day,
             "--out", $out, "--poll", $Poll, "--finish-by", $FinishBy)
$p = Start-Process -FilePath $Python -ArgumentList $argList -WorkingDirectory $root `
    -WindowStyle Hidden -PassThru `
    -RedirectStandardOutput $stdout -RedirectStandardError $stderr
Write-Output "watchdog started, PID $($p.Id)"
Write-Output "watching runner PID $RunnerPid"
Write-Output "guard log: $out"
Write-Output "report:    $report"
