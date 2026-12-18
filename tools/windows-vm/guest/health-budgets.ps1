# The Health budgets of design D4, measured on Windows (add-health-center,
# task 6.3): runs the MANUAL_ tests of HealthBudgetTest 20 times each, one at
# a time, and collects their "health budget: {json}" lines. Run in the
# desktop session, with nothing else running in the VM:
#
#   winvm.py job health-budgets --file tools/windows-vm/guest/health-budgets.ps1 --interactive
#
# Results, uploaded after each test as it finishes its 20 runs:
#   exchange/_results/health-budgets-<test>.jsonl  one measure per line
#   exchange/_results/health-budgets-<test>.json   the launcher's summary
# MANUAL_OpeningAndFirstValues takes about 20 s a run, MANUAL_CpuWhileOpen
# about 200 s.

$ErrorActionPreference = 'Stop'
$out = 'C:\vb\src\out\win-dev'
$logs = 'C:\vb\logs'
New-Item -ItemType Directory -Force $logs | Out-Null
$failed = 0

foreach ($test in 'MANUAL_OpeningAndFirstValues', 'MANUAL_CpuWhileOpen') {
  $summary = "$logs\health-budgets-$test.json"
  $stdout = "$logs\health-budgets-$test.txt"
  $lines = "$logs\health-budgets-$test.jsonl"
  Remove-Item -ErrorAction SilentlyContinue $summary, $stdout, $lines
  $started = Get-Date
  $run = Start-Process -FilePath "$out\vietbrowser_browser_tests.exe" -WorkingDirectory $out `
    -PassThru -RedirectStandardOutput $stdout -RedirectStandardError "$stdout.err" `
    -ArgumentList "--gtest_filter=HealthBudgetTest.$test", '--run-manual',
                  '--gtest_repeat=20', '--test-launcher-jobs=1',
                  '--test-launcher-retry-limit=0', '--test-launcher-timeout=300000',
                  '--test-launcher-print-test-stdio=always',
                  "--test-launcher-summary-output=$summary"
  # Keep the process handle: without it ExitCode is empty after the exit.
  $null = $run.Handle
  $run.WaitForExit()
  $code = $run.ExitCode
  if ($code -ne 0) { $failed++ }
  $seconds = [math]::Round(((Get-Date) - $started).TotalSeconds)
  Get-Content $stdout, "$stdout.err" -ErrorAction SilentlyContinue |
    Select-String -Pattern 'health budget: (\{.*\})' |
    ForEach-Object { $_.Matches[0].Groups[1].Value } |
    Set-Content -Encoding UTF8 $lines
  Write-Output "$test : exit $code, $seconds s, $((Get-Content $lines).Count) measures"
  foreach ($file in $summary, $lines) {
    if (Test-Path $file) {
      curl.exe -fsS -T $file "http://10.0.2.2:8080/_results/$(Split-Path -Leaf $file)"
    }
  }
}
exit $failed
