<#
Start the overnight run in a new detached process, so it keeps going after this
window closes. The runner keeps the computer awake and needs no window.

  $env:NODE_PW = 'the node password'
  powershell -NoProfile -ExecutionPolicy Bypass -File tools/start-overnight.ps1

Two networks at once, Ethernet and Wi-Fi (the 2-link soak only, see tools/overnight.py):

  powershell -NoProfile -ExecutionPolicy Bypass -File tools/start-overnight.ps1 `
      -HostName <Ethernet address> -WifiHost 10.80.211.251

The setup is checked first, and nothing starts when the check fails.

Optional: -Until 08:00, -HostName 10.80.211.251, -Com COM28, -Python <path>.
The report is docs/testruns/<date>-overnight-report.md.
#>
param(
    [string]$Until = "08:00",
    [string]$HostName = "10.80.211.251",
    [string]$WifiHost = "",
    [string]$Com = "COM28",
    [string]$Python = "python"
)
$ErrorActionPreference = "Stop"
if (-not $env:NODE_PW) {
    throw "NODE_PW is not set. Set it first: `$env:NODE_PW = 'the node password'"
}
$root = Split-Path -Parent (Split-Path -Parent $PSCommandPath)
$out = Join-Path $root "docs\testruns"
$day = Get-Date -Format "yyyy-MM-dd"
$stdout = Join-Path $out "$day-overnight-stdout.log"
$stderr = Join-Path $out "$day-overnight-stderr.log"
$argList = @("tools/overnight.py", "--host", $HostName)
if ($WifiHost) { $argList += @("--host", $WifiHost) }
$argList += @("--com", $Com, "--until", $Until)
Push-Location $root
& $Python @argList --check
$ready = $LASTEXITCODE
Pop-Location
if ($ready -ne 0) { throw "the check failed, so the overnight run was not started" }
$p = Start-Process -FilePath $Python -ArgumentList $argList -WorkingDirectory $root `
    -WindowStyle Hidden -PassThru `
    -RedirectStandardOutput $stdout -RedirectStandardError $stderr
Write-Output "overnight run started, PID $($p.Id)"
Write-Output "report: $(Join-Path $out "$day-overnight-report.md")"
Write-Output "log:    $(Join-Path $out "$day-overnight.log")"
