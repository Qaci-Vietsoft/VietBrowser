# Checks the AI agent on Windows with the installed package (add-ai-agent,
# task 6.5):
#   - the connector is in the installed package and is the built one;
#   - with no browser, it answers that VietBrowser must be started
#     (ai-agent/a-connector-for-mcp-clients#browser-not-running);
#   - with the browser running and the setting on, this user's connector
#     reaches the browser and lists the tools;
#   - a program of another user account cannot open the browser's named pipe
#     (ai-agent/a-connector-for-mcp-clients#another-user-account).
# The other account is made for the check and removed at the end, with its
# profile. Run in the desktop session, after winvm.py smoke has installed
# the staged build:
#
#   fork/scripts/winvm.py job agent-check --interactive \
#     --file tools/windows-vm/guest/agent-check.ps1
#
# The results go to the exchange folder as _results/agent-check.json.
#
# covers: ai-agent/a-connector-for-mcp-clients#another-user-account
# covers: ai-agent/a-connector-for-mcp-clients#browser-not-running

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$out = 'C:\vb\src\out\win-dev'
$work = 'C:\vb\agent-check'
$public = 'C:\Users\Public\vb-agent-check'
$userData = "$work\user-data"
$otherName = 'vbagentother'
$checks = [ordered]@{}
$started = Get-Date

function Write-Step([string]$text) {
  Write-Output ("{0,5:N1} s  {1}" -f ((Get-Date) - $started).TotalSeconds, $text)
}

function Set-Check([string]$name, [bool]$passed, [string]$detail) {
  $checks[$name] = [ordered]@{ passed = $passed; detail = $detail }
  Write-Step ("{0}: {1}: {2}" -f $(if ($passed) { 'PASS' } else { 'FAIL' }), $name, $detail)
}

# Starts a program, as this user or as $User, writes each of $Lines to its
# standard input and, after each request (a line with an id), reads one line
# of its answer, waiting at most 15 s. Returns the answers, then the rest of
# the output once standard input is closed.
function Invoke-Program {
  param([string]$Exe, [string[]]$Arguments = @(), [string[]]$Lines = @(),
        [string]$User = '', [securestring]$Password = $null)
  $info = New-Object System.Diagnostics.ProcessStartInfo
  $info.FileName = $Exe
  $info.Arguments = ($Arguments | ForEach-Object { '"' + $_ + '"' }) -join ' '
  $info.UseShellExecute = $false
  $info.RedirectStandardInput = $true
  $info.RedirectStandardOutput = $true
  $info.RedirectStandardError = $true
  $info.StandardOutputEncoding = New-Object System.Text.UTF8Encoding($false)
  $info.WorkingDirectory = $public
  if ($User) {
    $info.UserName = $User
    $info.Domain = $env:COMPUTERNAME
    $info.Password = $Password
    $info.LoadUserProfile = $true
  }
  $process = [System.Diagnostics.Process]::Start($info)
  $answers = @()
  foreach ($line in $Lines) {
    $process.StandardInput.Write($line + "`n")
    $process.StandardInput.Flush()
    if ($line -match '"id"') {
      $read = $process.StandardOutput.ReadLineAsync()
      if (-not $read.Wait(15000)) { $answers += '<no answer in 15 s>'; break }
      if ($null -eq $read.Result) { $answers += '<end of output>'; break }
      $answers += $read.Result
    }
  }
  $process.StandardInput.Close()
  $rest = $process.StandardOutput.ReadToEndAsync()
  if (-not $process.WaitForExit(60000)) { $process.Kill(); $process.WaitForExit() }
  [pscustomobject]@{
    Answers = $answers
    Rest = $rest.Result
    ExitCode = $process.ExitCode
    Errors = $process.StandardError.ReadToEnd()
  }
}

$initialize = '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"agent-check","version":"1"}}}'
$initialized = '{"jsonrpc":"2.0","method":"notifications/initialized"}'
$toolsList = '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'

# Tries to open a named pipe as the user who runs it; prints who that is and
# the Win32 error.
$probe = @'
param([string]$Path)
Add-Type -Namespace VbCheck -Name Kernel -MemberDefinition @"
[DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
public static extern IntPtr CreateFileW(string name, uint access, uint share,
    IntPtr security, uint disposition, uint flags, IntPtr template);
[DllImport("kernel32.dll")]
public static extern bool CloseHandle(IntPtr handle);
"@
$ErrorActionPreference = 'Stop'
Write-Output ("user: " + [System.Security.Principal.WindowsIdentity]::GetCurrent().Name)
# GENERIC_READ | GENERIC_WRITE; written in decimal, since PowerShell reads
# 0xC0000000 as a negative Int32. 3 is OPEN_EXISTING.
[uint32]$access = 3221225472
$handle = [VbCheck.Kernel]::CreateFileW($Path, $access, 0, [IntPtr]::Zero, 3, 0, [IntPtr]::Zero)
$errorCode = [System.Runtime.InteropServices.Marshal]::GetLastWin32Error()
if ($handle -eq [IntPtr](-1)) {
  Write-Output "open: error $errorCode"
} elseif ($handle -is [IntPtr]) {
  [void][VbCheck.Kernel]::CloseHandle($handle)
  Write-Output 'open: opened'
} else {
  Write-Output 'open: not tried'
}
'@

$browserStartedHere = $false
$otherMade = $false
try {
  Remove-Item -Recurse -Force $work, $public -ErrorAction SilentlyContinue
  New-Item -ItemType Directory -Force $work, $public | Out-Null
  Set-Content -Encoding UTF8 "$public\probe.ps1" $probe

  # 1. The connector in the installed package.
  $entry = Get-ChildItem 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall' |
    ForEach-Object { Get-ItemProperty $_.PSPath } |
    Where-Object { $_.DisplayIcon -like '*vietbrowser.exe*' } | Select-Object -First 1
  if (-not $entry) { throw 'VietBrowser is not installed: run winvm.py smoke first' }
  $browser = Join-Path $entry.InstallLocation 'vietbrowser.exe'
  $installed = Get-ChildItem $entry.InstallLocation -Recurse -Filter 'vietbrowser-agent-mcp.exe' |
    Select-Object -First 1
  if (-not $installed) {
    Set-Check 'installed-connector' $false "no vietbrowser-agent-mcp.exe under $($entry.InstallLocation)"
    throw 'no installed connector'
  }
  $sameAsBuilt = (Get-FileHash $installed.FullName).Hash -eq (Get-FileHash "$out\vietbrowser-agent-mcp.exe").Hash
  $relative = $installed.FullName.Substring($entry.InstallLocation.TrimEnd('\').Length + 1)
  Set-Check 'installed-connector' $sameAsBuilt ("<install folder>\$relative, $($installed.Length) bytes, " +
    "version $($entry.DisplayVersion), same as the built file: $sameAsBuilt")

  # 2. No browser running.
  $result = Invoke-Program -Exe $installed.FullName -Arguments @("--user-data-dir=$userData") -Lines @($initialize)
  $answer = $result.Answers[0]
  Set-Check 'browser-not-running' (($answer -like '*VietBrowser is not running*') -and ($answer -like '*"error"*')) $answer

  # 3. The installed browser with the setting on, for this user.
  New-Item -ItemType Directory -Force "$userData\Default" | Out-Null
  Set-Content -Encoding ascii "$userData\First Run" ''
  Set-Content -Encoding ascii "$userData\Default\Preferences" '{"vietbrowser":{"ai_agent":{"enabled":true}}}'
  # Started from an elevated job, vietbrowser.exe starts itself again without
  # elevation and exits; the browser is found by its user data folder.
  $browserStarted = Get-Date
  Start-Process -FilePath $browser -ArgumentList @(
    "--user-data-dir=`"$userData`"", '--no-first-run', '--no-default-browser-check', 'about:blank')
  $browserStartedHere = $true
  $pipe = $null
  for ($i = 0; $i -lt 60 -and -not $pipe; $i++) {
    Start-Sleep -Milliseconds 500
    $pipe = [System.IO.Directory]::GetFiles('\\.\pipe\') | Where-Object { $_ -like '*vietbrowser-agent.*' }
  }
  if (@($pipe).Count -ne 1) {
    Set-Check 'pipe-opened' $false "pipes found: $(@($pipe) -join ', ')"
    throw 'no single agent pipe'
  }
  $pipe = @($pipe)[0]
  Set-Check 'pipe-opened' $true ('\\.\pipe\vietbrowser-agent.<hash>, ' +
    "$([math]::Round(((Get-Date) - $browserStarted).TotalSeconds, 1)) s after the start")

  # 4. This user's connector reaches the browser. tools/list is answered
  # before the user's Allow; no tool runs.
  $result = Invoke-Program -Exe $installed.FullName -Arguments @("--user-data-dir=$userData") `
    -Lines @($initialize, $initialized, $toolsList)
  $server = $null; $tools = @()
  try {
    $server = ($result.Answers[0] | ConvertFrom-Json).result.serverInfo
    $tools = @(($result.Answers[1] | ConvertFrom-Json).result.tools | ForEach-Object { $_.name })
  } catch { }
  Set-Check 'same-user-connector' (($server.name -eq 'vietbrowser') -and ($tools.Count -eq 15)) `
    ("server '$($server.name)' $($server.version), $($tools.Count) tools: $($tools -join ' ')")

  # 5. Another user account.
  # New-LocalUser, not "net user": that asks a yes/no question for a
  # password longer than 14 characters, and nothing would answer it.
  $password = 'Vb-' + [guid]::NewGuid().ToString('N').Substring(0, 20) + '!a1'
  $secure = ConvertTo-SecureString $password -AsPlainText -Force
  New-LocalUser -Name $otherName -Password $secure -PasswordNeverExpires `
    -Description 'VietBrowser agent check, removed at the end' | Out-Null
  $otherMade = $true
  Copy-Item $installed.FullName "$public\vietbrowser-agent-mcp.exe"
  $powershell = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
  $probeArguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "$public\probe.ps1", '-Path', $pipe)

  $result = Invoke-Program -Exe $powershell -Arguments $probeArguments -User $otherName -Password $secure
  $lines = ($result.Rest -split "`r?`n") | Where-Object { $_ }
  $who = ($lines | Where-Object { $_ -like 'user: *' }) -replace '^user: ', ''
  $open = ($lines | Where-Object { $_ -like 'open: *' }) -replace '^open: ', ''
  Set-Check 'other-user-refused' (($who -like "*\$otherName") -and ($open -eq 'error 5')) `
    ("as $who, CreateFileW on the pipe: $open (5 is ERROR_ACCESS_DENIED)" +
     $(if ($result.Errors) { "; stderr: $($result.Errors.Trim())" } else { '' }))

  $result = Invoke-Program -Exe "$public\vietbrowser-agent-mcp.exe" -Arguments @("--user-data-dir=$userData") `
    -Lines @($initialize, $initialized, $toolsList) -User $otherName -Password $secure
  $answer = $result.Answers[0]
  Set-Check 'other-user-connector' (($answer -like '*"error"*') -and ($answer -notlike '*serverInfo*')) $answer

  # The same probe as this user opens the pipe: the refusal above is the
  # account's, not the probe's.
  $result = Invoke-Program -Exe $powershell -Arguments $probeArguments
  $lines = ($result.Rest -split "`r?`n") | Where-Object { $_ }
  $open = ($lines | Where-Object { $_ -like 'open: *' }) -replace '^open: ', ''
  Set-Check 'same-user-probe' ($open -eq 'opened') "as this user, CreateFileW on the pipe: $open"
} catch {
  Write-Step "stopped: $($_.Exception.Message)"
  $checks['script'] = [ordered]@{ passed = $false; detail = $_.Exception.Message }
} finally {
  # Only what this script started or made.
  if ($browserStartedHere) {
    Get-CimInstance Win32_Process -Filter "Name='vietbrowser.exe'" |
      Where-Object { $_.CommandLine -like "*$userData*" } |
      ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    Write-Step 'stopped the browser this script started'
  }
  if ($otherMade) {
    Remove-LocalUser -Name $otherName
    Get-CimInstance Win32_UserProfile | Where-Object { $_.LocalPath -like "*\$otherName*" } |
      Remove-CimInstance
    Write-Step "removed the account $otherName and its profile"
  }
  Start-Sleep -Seconds 2
  Remove-Item -Recurse -Force $work, $public -ErrorAction SilentlyContinue
}

$passed = @($checks.Values | Where-Object { -not $_.passed }).Count -eq 0 -and $checks.Count -gt 0
$report = [ordered]@{
  passed = $passed
  seconds = [math]::Round(((Get-Date) - $started).TotalSeconds, 1)
  windows = (Get-CimInstance Win32_OperatingSystem).Caption + ' ' + (Get-CimInstance Win32_OperatingSystem).Version
  checks = $checks
}
$report | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 "$env:TEMP\agent-check.json"
curl.exe -fsS -T "$env:TEMP\agent-check.json" http://10.0.2.2:8080/_results/agent-check.json
Write-Step "passed: $passed"
if ($passed) { exit 0 } else { exit 1 }
