# The browser's program file on Windows, and the profile across the rename
# (rebrand-addresses-and-program-name task 4.4; spec program-file-name).
# Run in the desktop session, after the new build is staged and unpacked
# (winvm.py stage-build, then the unpack-build job):
#
#   winvm.py program-name --previous INSTALLER
#
# which puts the previous development build's installer (it ran as
# chrome.exe), profile_carryover_check.py and fill-folder-dialog.ps1 in
# exchange/_program, then runs this as an interactive job. The new build's
# installer is C:\vb\src\out\win-dev\mini_installer.exe.
#
#  1. Uninstalls any VietBrowser of this user, keeping its data.
#  2. Installs the previous build; through its pages, adds a bookmark and an
#     unpacked extension (developer mode, "Load unpacked"); uninstalls it,
#     keeping data, as the tester instructions say.
#  3. Installs the new build and checks: the folder has vietbrowser.exe and no
#     chrome.exe; the file's properties; the bookmark and the extension; the
#     desktop and Start menu shortcuts; App Paths, and Start-Process
#     vietbrowser (the Run dialog's lookup) with three tabs, whose processes
#     Get-Process lists; the default-browser registration, and a link opened
#     through it; the uninstall entry's icon.
#  4. Uninstalls it, keeping data: vietbrowser.exe and the shortcuts are gone.
# Every step is timed. The report goes to exchange/_results/program-name-windows.json.
#
# covers: program-file-name/program-file-on-windows#new-installation
# covers: program-file-name/program-file-on-windows#task-manager
# covers: program-file-name/windows-shortcuts-and-registrations-use-the-program-file#shortcuts
# covers: program-file-name/windows-shortcuts-and-registrations-use-the-program-file#default-browser
# covers: program-file-name/windows-shortcuts-and-registrations-use-the-program-file#run-dialog
# covers: program-file-name/windows-shortcuts-and-registrations-use-the-program-file#uninstall-entry
# covers: program-file-name/the-profile-survives-the-new-program-name#windows-development-build-installed-before-the-rename

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$work = 'C:\vb\program-name'
$python = 'C:\vb\python\python.exe'
$newInstaller = 'C:\vb\src\out\win-dev\mini_installer.exe'
$extension = "$work\extension"
$report = [ordered]@{ checks = [ordered]@{}; timings = [ordered]@{} }
$failed = New-Object System.Collections.Generic.List[string]

function Check([string] $name, $ok, $detail) {
  $report.checks[$name] = [ordered]@{ ok = [bool]$ok; detail = $detail }
  if (-not $ok) { $failed.Add($name) }
  $mark = if ($ok) { 'PASS' } else { 'FAIL' }
  Write-Host "$mark $name : $(($detail | ConvertTo-Json -Compress -Depth 5))"
}

function Timed([string] $label, [scriptblock] $block) {
  $started = Get-Date
  $value = & $block
  $seconds = [math]::Round(((Get-Date) - $started).TotalSeconds, 1)
  $report.timings[$label] = $seconds
  Write-Host "  ($label`: $seconds s)"
  return $value
}

function Get-Entries {
  foreach ($hive in 'HKCU:', 'HKLM:') {
    Get-ChildItem "$hive\Software\Microsoft\Windows\CurrentVersion\Uninstall" -ErrorAction SilentlyContinue |
      ForEach-Object { Get-ItemProperty $_.PSPath } |
      Where-Object { $_.DisplayName -like 'VietBrowser*' }
  }
}

function Install([string] $installer) {
  $process = Start-Process -FilePath $installer -Wait -PassThru `
    -ArgumentList '--verbose-logging', '--do-not-launch-chrome'
  if ($process.ExitCode -ne 0) { throw "$installer exited with $($process.ExitCode)" }
  $entry = @(Get-Entries)[0]
  if (-not $entry) { throw "$installer wrote no uninstall entry" }
  return $entry
}

# Settings' uninstall command, with --force-uninstall in place of the
# question; browsing data is kept (setup deletes it only when asked to).
function Uninstall-KeepingData($entry) {
  if ($entry.UninstallString -notmatch '^"([^"]+)"\s*(.*)$') {
    throw "unexpected uninstall command: $($entry.UninstallString)"
  }
  $process = Start-Process -FilePath $Matches[1] -Wait -PassThru `
    -ArgumentList "$($Matches[2]) --force-uninstall"
  return [ordered]@{ command = "$($entry.UninstallString) --force-uninstall"; exit = $process.ExitCode }
}

# The uninstaller removes some files after it exits.
function Wait-Gone([string] $path) {
  $deadline = (Get-Date).AddSeconds(15)
  while ((Test-Path $path) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
  return -not (Test-Path $path)
}

function Browser-Processes([string] $folder) {
  Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($folder) }
}

# Closes the browser's windows as a user does, so the profile is written.
function Close-Browser([string] $folder) {
  foreach ($process in Get-Process -ErrorAction SilentlyContinue) {
    $path = $null
    try { $path = $process.Path } catch { }
    if ($path -and $path.StartsWith($folder) -and $process.MainWindowHandle -ne 0) {
      [void] $process.CloseMainWindow()
    }
  }
  $deadline = (Get-Date).AddSeconds(30)
  while ((Browser-Processes $folder) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
  $left = @(Browser-Processes $folder)
  foreach ($process in $left) { Stop-Process -Id $process.ProcessId -Force -ErrorAction SilentlyContinue }
  return $left.Count
}

function Wait-Browser([string] $folder, [int] $seconds) {
  $deadline = (Get-Date).AddSeconds($seconds)
  while (-not (Browser-Processes $folder | Where-Object { $_.CommandLine -notmatch '--type=' }) -and
         (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
}

function Profile-Check([string] $program, [string] $mode) {
  $ErrorActionPreference = 'Continue'
  $lines = & $python -I -X utf8 "$work\profile_carryover_check.py" $program $mode `
    --extension $extension --folder-dialog "$work\fill-folder-dialog.ps1" 2>&1 | ForEach-Object { "$_" }
  $json = $lines | Where-Object { $_.StartsWith('{') } | Select-Object -Last 1
  if (-not $json) { return [pscustomobject]@{ found = $false; error = "no result: $($lines -join ' | ')" } }
  return $json | ConvertFrom-Json
}

function Shortcuts([string] $folder) {
  $shell = New-Object -ComObject WScript.Shell
  $places = @([Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('CommonDesktopDirectory'),
              [Environment]::GetFolderPath('Programs'), [Environment]::GetFolderPath('CommonPrograms'))
  foreach ($place in $places) {
    Get-ChildItem $place -Filter *.lnk -Recurse -ErrorAction SilentlyContinue | ForEach-Object {
      $target = $shell.CreateShortcut($_.FullName).TargetPath
      if ($target -and $target.StartsWith($folder)) { [ordered]@{ shortcut = $_.FullName; target = $target } }
    }
  }
}

# --- Files from the exchange folder, and the test extension.
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force "$work\previous", $extension | Out-Null
foreach ($file in 'previous/mini_installer.exe', 'profile_carryover_check.py', 'fill-folder-dialog.ps1') {
  curl.exe -fsS -o (Join-Path $work $file) "http://10.0.2.2:8080/_program/$file"
  if ($LASTEXITCODE -ne 0) { throw "could not fetch $file" }
}
[System.IO.File]::WriteAllText("$extension\manifest.json", (
  '{"manifest_version": 3, "name": "VietBrowser profile check extension", "version": "1.0",' +
  ' "description": "Test extension of the program-name check (rebrand-addresses-and-program-name 4.4)."}'))
$running = @(Get-Process chrome, vietbrowser -ErrorAction SilentlyContinue)
if ($running) { throw "a browser is running: $(($running | ForEach-Object { "$($_.Name) $($_.Id)" }) -join ', ')" }

# --- 1. No VietBrowser installed; data kept.
foreach ($entry in @(Get-Entries)) {
  $removed = Timed 'uninstall what was installed' { Uninstall-KeepingData $entry }
  Write-Host "removed $($entry.DisplayName) $($entry.DisplayVersion) from $($entry.InstallLocation): exit $($removed.exit)"
}
Check 'nothing installed at the start' (-not @(Get-Entries)) @()

# --- 2. The previous build: a bookmark and an extension.
$entry = Timed 'install the previous build' { Install "$work\previous\mini_installer.exe" }
$previousDir = $entry.InstallLocation
Check 'the previous build runs as chrome.exe' ((Test-Path "$previousDir\chrome.exe") -and -not (Test-Path "$previousDir\vietbrowser.exe")) $previousDir
$added = Timed 'previous build: add a bookmark and an extension' { Profile-Check "$previousDir\chrome.exe" 'add' }
Check 'previous build: bookmark and extension added' ($added.found -and -not $added.error) $added
$closedLeft = Close-Browser $previousDir
$removed = Timed 'uninstall the previous build, keeping data' { Uninstall-KeepingData $entry }
$profileDir = if ($added.profile_path) { Split-Path -Parent $added.profile_path } else { '' }
Check 'previous build removed, data kept' ((Wait-Gone "$previousDir\chrome.exe") -and -not @(Get-Entries) -and
  $profileDir -and (Test-Path "$profileDir\Default\Bookmarks")) ([ordered]@{ uninstall = $removed; profile = $profileDir; left_running = $closedLeft })

# --- 3. The new build.
$entry = Timed 'install the new build' { Install $newInstaller }
$dir = $entry.InstallLocation
$program = Join-Path $dir 'vietbrowser.exe'
$chromeFiles = @(Get-ChildItem $dir -Recurse -Filter chrome.exe -ErrorAction SilentlyContinue | ForEach-Object FullName)
$info = (Get-Item $program -ErrorAction SilentlyContinue).VersionInfo
Check 'new installation: vietbrowser.exe and no chrome.exe' ((Test-Path $program) -and -not $chromeFiles) ([ordered]@{ folder = $dir; chrome_exe = $chromeFiles })
Check 'new installation: the file''s properties' ($info -and $info.OriginalFilename -eq 'vietbrowser.exe' -and
  $info.FileDescription -eq 'VietBrowser' -and $info.ProductName -eq 'VietBrowser') ([ordered]@{
    original_file_name = $info.OriginalFilename; description = $info.FileDescription; product = $info.ProductName })

$found = Timed 'new build: open the profile' { Profile-Check $program 'find' }
Check 'profile: the same bookmark and extension' ($found.found -and -not $found.error -and
  $found.profile_path -eq $added.profile_path) ([ordered]@{ before = $added; after = $found })
[void] (Close-Browser $dir)

$links = @(Shortcuts $dir)
$desktop = @($links | Where-Object { $_.shortcut -like "$([Environment]::GetFolderPath('Desktop'))*" -or
                                     $_.shortcut -like "$([Environment]::GetFolderPath('CommonDesktopDirectory'))*" })
$start = @($links | Where-Object { $_.shortcut -like '*\Start Menu\*' })
$oldLinks = @($links + @(Shortcuts $previousDir) | Where-Object { $_.target -notlike '*\vietbrowser.exe' -and $_.target -like '*\chrome.exe' })
Check 'shortcuts: desktop and Start menu target vietbrowser.exe' ($desktop.Count -ge 1 -and $start.Count -ge 1 -and
  -not @($desktop + $start | Where-Object { $_.target -ne $program }) -and -not $oldLinks) ([ordered]@{ shortcuts = $links; to_chrome_exe = $oldLinks })

$appPath = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\vietbrowser.exe' -ErrorAction SilentlyContinue
$oldAppPath = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\chrome.exe' -ErrorAction SilentlyContinue
Check 'App Paths: vietbrowser.exe' ($appPath -and $appPath.'(default)' -eq $program -and
  -not ($oldAppPath -and $oldAppPath.'(default)'.StartsWith($dir))) ([ordered]@{
    vietbrowser_exe = $appPath.'(default)'; chrome_exe = $oldAppPath.'(default)' })

# The Run dialog finds a program by its App Paths entry, as Start-Process does.
$startError = ''
Timed 'Start-Process vietbrowser with three tabs' {
  try {
    Start-Process vietbrowser -ArgumentList 'chrome://version/', 'chrome://credits/', 'chrome://terms/'
    Wait-Browser $dir 30
    Start-Sleep -Seconds 8
  } catch { $script:startError = $_.Exception.Message }
} | Out-Null
$processes = @(Browser-Processes $dir)
$names = @($processes | ForEach-Object { $_.Name } | Sort-Object -Unique)
$kinds = [ordered]@{}
foreach ($process in $processes) {
  $kind = if ($process.CommandLine -match '--type=([a-z-]+)') { $Matches[1] } else { 'browser' }
  $kinds[$kind] = 1 + [int] $kinds[$kind]
}
$chromeProcesses = @(Get-Process chrome -ErrorAction SilentlyContinue)
Check 'Run dialog: Start-Process vietbrowser opens VietBrowser' ($kinds['browser'] -ge 1) ([ordered]@{
  processes = $processes.Count; error = $startError })
Check 'Task Manager: every process is vietbrowser.exe' ($names.Count -eq 1 -and $names[0] -eq 'vietbrowser.exe' -and
  $kinds['renderer'] -ge 3 -and -not $chromeProcesses) ([ordered]@{ names = $names; kinds = $kinds; chrome_exe = $chromeProcesses.Count })
[void] (Close-Browser $dir)

# The default-browser registration: what Windows runs to open a link when
# VietBrowser is the default. Windows 11 lets only the user choose the
# default, so the check runs the registered command itself.
$commands = @()
foreach ($root in 'HKCU:\Software\Clients\StartMenuInternet', 'HKCU:\Software\Classes') {
  foreach ($key in Get-ChildItem $root -ErrorAction SilentlyContinue) {
    $command = (Get-ItemProperty "$($key.PSPath)\shell\open\command" -ErrorAction SilentlyContinue).'(default)'
    if ($command -and $command.Contains($dir)) { $commands += [ordered]@{ key = $key.PSChildName; command = $command } }
  }
}
$progId = @($commands | Where-Object { $_.command -match '%1' } | Select-Object -First 1)
$capabilities = Get-ChildItem 'HKCU:\Software\Clients\StartMenuInternet' -ErrorAction SilentlyContinue |
  Where-Object { (Get-ItemProperty "$($_.PSPath)\shell\open\command" -ErrorAction SilentlyContinue).'(default)' -like "*$dir*" }
Set-Content -Encoding ascii "$work\link.html" '<!doctype html><title>link from another program</title><p>opened</p>'
$link = 'file:///' + ("$work\link.html" -replace '\\', '/')
$opened = $null
$linkError = ''
if ($progId) {
  $run = $progId[0].command.Replace('%1', $link)
  if ($run -match '^"([^"]+)"\s*(.*)$') {
    $exe, $arguments = $Matches[1], $Matches[2]
    Timed 'open a link through the registration' {
      try {
        Start-Process -FilePath $exe -ArgumentList $arguments
        Wait-Browser $dir 30
        Start-Sleep -Seconds 3
      } catch { $script:linkError = $_.Exception.Message }
    } | Out-Null
    $opened = @(Browser-Processes $dir | Where-Object { $_.CommandLine -notmatch '--type=' -and $_.CommandLine.Contains($link) })
  }
}
Check 'default browser: the registration opens links with vietbrowser.exe' ($commands.Count -ge 2 -and $capabilities -and
  -not @($commands | Where-Object { $_.command -notlike "*\vietbrowser.exe*" }) -and $opened) ([ordered]@{
    commands = $commands; link_opened_by = @($opened | ForEach-Object { $_.ExecutablePath }); error = $linkError })
[void] (Close-Browser $dir)

$icon = ($entry.DisplayIcon -split ',')[0].Trim('"')
Add-Type -AssemblyName System.Drawing
$iconOk = (Test-Path $icon) -and [System.Drawing.Icon]::ExtractAssociatedIcon($icon)
Check 'uninstall entry: icon from vietbrowser.exe' ($icon -eq $program -and $iconOk) ([ordered]@{
  name = $entry.DisplayName; version = $entry.DisplayVersion; icon = $entry.DisplayIcon; publisher = $entry.Publisher })

# --- 4. Uninstalling the new build removes the program and the shortcuts.
$removed = Timed 'uninstall the new build, keeping data' { Uninstall-KeepingData $entry }
Check 'uninstall: vietbrowser.exe, shortcuts and App Paths removed, data kept' ((Wait-Gone $program) -and
  -not @(Shortcuts $dir) -and -not (Test-Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\vietbrowser.exe') -and
  -not @(Get-Entries) -and (Test-Path "$profileDir\Default\Bookmarks")) ([ordered]@{ uninstall = $removed })

$report.failed = @($failed)
$report.passed = ($failed.Count -eq 0)
$json = $report | ConvertTo-Json -Depth 8
[System.IO.File]::WriteAllText("$work\report.json", $json)
curl.exe -fsS -T "$work\report.json" http://10.0.2.2:8080/_results/program-name-windows.json
Write-Host "program-name check: $(if ($report.passed) { 'PASS' } else { 'FAIL: ' + ($failed -join '; ') })"
if ($report.passed) { exit 0 } else { exit 1 }
