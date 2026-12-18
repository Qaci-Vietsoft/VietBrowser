# The Health traffic test on Windows (add-health-center, task 6.2):
# HealthTrafficTest keeps the Health panel and page open for 60 s and checks,
# with the browser's own request log, that neither makes a request. This
# script runs it and also watches from outside, twice a second, the TCP
# connections and UDP endpoints of every vietbrowser_browser_tests.exe
# process (the launcher, the browser and its child processes). It records
# remote addresses only when they are not this computer's own (loopback);
# local addresses are not recorded. For each address that is not loopback it
# also records when it was first seen and the kind of process that held it
# (from its --type switch; no other part of the command line). A connection
# that opens and closes between two looks is not seen. Run in the desktop
# session:
#
#   winvm.py job health-traffic --file tools/windows-vm/guest/health-traffic.ps1 --interactive
#
# Results: exchange/_results/health-traffic.json (the launcher's summary) and
# exchange/_results/health-traffic-connections.json (this script's report).

$ErrorActionPreference = 'Stop'
# The tests to watch; a baseline copy of this script changes only this line
# and the names of its result files.
$filter = 'HealthTrafficTest.*'
$out = 'C:\vb\src\out\win-dev'
$logs = 'C:\vb\logs'
New-Item -ItemType Directory -Force $logs | Out-Null
$summary = "$logs\health-traffic.json"
$report = "$logs\health-traffic-connections.json"
$stdout = "$logs\health-traffic-launcher.txt"
Remove-Item -ErrorAction SilentlyContinue $summary, $report, $stdout

function Test-Loopback([string] $address) {
  return $address -eq '::1' -or $address.StartsWith('127.')
}
function Test-Unspecified([string] $address) {
  return $address -eq '0.0.0.0' -or $address -eq '::'
}

$started = Get-Date
$test = Start-Process -FilePath "$out\vietbrowser_browser_tests.exe" -WorkingDirectory $out `
  -PassThru -RedirectStandardOutput $stdout `
  -ArgumentList "--gtest_filter=$filter", '--test-launcher-jobs=1',
                '--test-launcher-retry-limit=0', "--test-launcher-summary-output=$summary"
# Keep the process handle: without it ExitCode is empty after the exit.
$null = $test.Handle

$samples = 0
$processes = @{}
$tcp = @{ loopback = 0; listening = 0; other = 0 }
$udp = @{ loopback = 0; any = 0; other = 0 }
$others = [ordered]@{}
# The kind of process: the launcher, the browser (the test's own process,
# which the launcher starts with --single-process-tests), or its child's
# --type and --utility-sub-type.
function Get-Kind([uint32] $id) {
  $line = (Get-CimInstance Win32_Process -Filter "ProcessId=$id" -ErrorAction SilentlyContinue).CommandLine
  if (-not $line) { return 'ended' }
  if ($line -notmatch '--type=' -and $line -notmatch '--single-process-tests') { return 'launcher' }
  $kind = 'browser'
  if ($line -match '--type=(\S+)') { $kind = $Matches[1] }
  if ($line -match '--utility-sub-type=(\S+)') { $kind += ' ' + $Matches[1] }
  return $kind
}
function Add-Other([string] $key, [uint32] $id) {
  if (-not $others.Contains($key)) {
    $others[$key] = [ordered]@{
      first_seen_s = [math]::Round(((Get-Date) - $started).TotalSeconds, 1)
      process = Get-Kind $id
    }
  }
}
while (-not $test.HasExited) {
  $ids = @(Get-Process -Name vietbrowser_browser_tests -ErrorAction SilentlyContinue |
           ForEach-Object { [uint32] $_.Id })
  if ($ids.Count -gt 0) {
    $samples++
    foreach ($id in $ids) { $processes[$id] = $true }
    foreach ($c in @(Get-NetTCPConnection -OwningProcess $ids -ErrorAction SilentlyContinue)) {
      if ($c.State -eq 'Listen' -or (Test-Unspecified $c.RemoteAddress)) { $tcp.listening++ }
      elseif (Test-Loopback $c.RemoteAddress) { $tcp.loopback++ }
      else {
        $tcp.other++
        Add-Other "tcp $($c.RemoteAddress) port $($c.RemotePort)" $c.OwningProcess
      }
    }
    foreach ($e in @(Get-NetUDPEndpoint -OwningProcess $ids -ErrorAction SilentlyContinue)) {
      if (Test-Loopback $e.LocalAddress) { $udp.loopback++ }
      elseif (Test-Unspecified $e.LocalAddress) {
        $udp.any++
        Add-Other "udp bound to all addresses, port $($e.LocalPort)" $e.OwningProcess
      }
      else { $udp.other++ }
    }
  }
  Start-Sleep -Milliseconds 500
}
$test.WaitForExit()
$code = $test.ExitCode
$seconds = [math]::Round(((Get-Date) - $started).TotalSeconds, 1)
Get-Content $stdout -Tail 6

[ordered]@{
  exit_code = $code
  seconds = $seconds
  samples = $samples
  processes_seen = $processes.Count
  tcp_connection_sightings = $tcp
  udp_endpoint_sightings = $udp
  filter = $filter
  not_loopback = $others
} | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 $report
Get-Content $report

foreach ($file in $summary, $report) {
  if (Test-Path $file) {
    curl.exe -fsS -T $file "http://10.0.2.2:8080/_results/$(Split-Path -Leaf $file)"
  }
}
Write-Output "HealthTrafficTest: exit $code, $seconds s"
exit $code
