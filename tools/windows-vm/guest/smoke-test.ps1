# Installs the staged build with its own installer, for the signed-in user,
# then runs fork/scripts/smoke_test.py against the installed browser
# (platform-support/release-platforms#smoke-test-on-each-release-platform, on a
# development build). Run in the desktop session:
#
#   fork/scripts/winvm.py smoke     (stages smoke_test.py and a test certificate,
#                                    then runs this as an interactive job)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$out = 'C:\vb\src\out\win-dev'
$smoke = 'C:\vb\smoke'
if (Test-Path $smoke) { Remove-Item -Recurse -Force $smoke }
New-Item -ItemType Directory -Force "$smoke\cert" | Out-Null
foreach ($file in 'smoke_test.py', 'cert/cert.pem', 'cert/key.pem') {
  curl.exe -fsS -o (Join-Path $smoke $file) "http://10.0.2.2:8080/_smoke/$file"
  if ($LASTEXITCODE -ne 0) { throw "could not fetch $file" }
}

# 1. Install for this user with the build's installer.
$started = Get-Date
$installer = Start-Process -FilePath "$out\mini_installer.exe" -Wait -PassThru `
  -ArgumentList '--verbose-logging', '--do-not-launch-chrome'
Write-Output "installer: exit $($installer.ExitCode), $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"
if ($installer.ExitCode -ne 0) {
  Get-ChildItem $env:TEMP -Filter '*installer*.log' | ForEach-Object { Get-Content $_.FullName -Tail 40 }
  throw 'the installer failed'
}

# What Windows now records about the program.
$entry = Get-ChildItem 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall' |
  ForEach-Object { Get-ItemProperty $_.PSPath } |
  Where-Object { $_.DisplayIcon -like '*vietbrowser.exe*' } | Select-Object -First 1
if (-not $entry) { throw 'the installer wrote no uninstall entry' }
Write-Output ("uninstall entry: name '$($entry.DisplayName)', version $($entry.DisplayVersion), " +
  "publisher '$($entry.Publisher)', folder $($entry.InstallLocation)")
$browser = Join-Path $entry.InstallLocation 'vietbrowser.exe'
$info = (Get-Item $browser).VersionInfo
Write-Output "vietbrowser.exe: product '$($info.ProductName)', company '$($info.CompanyName)', version $($info.ProductVersion)"
Get-ChildItem 'HKCU:\Software\Classes' | Where-Object { $_.PSChildName -like '*HTM*' } |
  ForEach-Object { "  ProgID: $($_.PSChildName)" }

# 2. The smoke test, with the installed browser.
$ErrorActionPreference = 'Continue'
cmd.exe /c "C:\vb\python\python.exe -I -X utf8 $smoke\smoke_test.py --browser `"$browser`" --chromedriver $out\chromedriver.exe --certificate-dir $smoke\cert > $smoke\report.json"
$code = $LASTEXITCODE
Get-Content -Encoding UTF8 "$smoke\report.json"
curl.exe -fsS -T "$smoke\report.json" http://10.0.2.2:8080/_results/smoke-windows.json
Write-Output "smoke_test.py: exit $code"
exit $code
