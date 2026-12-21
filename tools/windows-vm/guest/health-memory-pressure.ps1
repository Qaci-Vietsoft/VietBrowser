# Real memory pressure and the Health status line on Windows
# (add-health-center, task 6.2): runs health_memory_pressure.py against the
# staged build's vietbrowser.exe and ChromeDriver, in the desktop session.
#
#   copy tools/windows-vm/guest/health_memory_pressure.py to exchange/_health/
#   winvm.py job health-pressure --file tools/windows-vm/guest/health-memory-pressure.ps1 --interactive
#
# Report: exchange/_results/health-memory-pressure.json

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$out = 'C:\vb\src\out\win-dev'
$work = 'C:\vb\health'
New-Item -ItemType Directory -Force $work | Out-Null
$script = "$work\health_memory_pressure.py"
$report = "$work\health-memory-pressure.json"
Remove-Item -ErrorAction SilentlyContinue $report
curl.exe -fsS -o $script http://10.0.2.2:8080/_health/health_memory_pressure.py
if ($LASTEXITCODE -ne 0) { throw 'could not fetch health_memory_pressure.py' }

$started = Get-Date
$ErrorActionPreference = 'Continue'
cmd.exe /c "C:\vb\python\python.exe -I -X utf8 $script --browser $out\chrome.exe --chromedriver $out\chromedriver.exe > $report"
$code = $LASTEXITCODE
Get-Content -Encoding UTF8 $report
curl.exe -fsS -T $report http://10.0.2.2:8080/_results/health-memory-pressure.json
Write-Output "health_memory_pressure.py: exit $code, $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"
exit $code
