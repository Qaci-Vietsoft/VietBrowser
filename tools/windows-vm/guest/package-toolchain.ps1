# Packages the installed Visual Studio and Windows SDK as the toolchain zip
# that Chromium's Linux cross build of Windows uses, with depot_tools'
# win_toolchain/package_from_installed.py, and uploads it to the exchange
# folder (_toolchain/<hash>.zip).
#
# fork/scripts/winvm.py puts the two depot_tools scripts in
# exchange/_toolchain first, the packaging script with one change: vswhere is
# asked for every product ("-products *"), because Build Tools is not the
# Visual Studio product it looks for by default.
#
#   fork/scripts/winvm.py job package-toolchain --file tools/windows-vm/guest/package-toolchain.ps1

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$work = 'C:\vb\toolchain'
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force $work | Out-Null
Set-Location $work

foreach ($name in 'package_from_installed.py', 'get_toolchain_if_necessary.py') {
  curl.exe -fsS -o $name "http://10.0.2.2:8080/_toolchain/$name"
  if ($LASTEXITCODE -ne 0) { throw "could not fetch $name" }
}

$started = Get-Date
& C:\vb\python\python.exe package_from_installed.py 2026 -w 10.0.28000.0
if ($LASTEXITCODE -ne 0) { throw "package_from_installed.py failed ($LASTEXITCODE)" }
Write-Output "packaged in $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"

$zip = Get-ChildItem -Filter *.zip | Select-Object -First 1
if (-not $zip) { throw 'no zip was written' }
$hash = (Get-FileHash -Algorithm SHA256 $zip.FullName).Hash.ToLower()
Write-Output "zip: $($zip.Name), $([math]::Round($zip.Length / 1GB, 2)) GB, sha256 $hash"
Set-Content -Encoding ascii -Path "$($zip.FullName).sha256" -Value "$hash  $($zip.Name)"

$started = Get-Date
curl.exe -fsS -T $zip.FullName "http://10.0.2.2:8080/_toolchain/$($zip.Name)"
if ($LASTEXITCODE -ne 0) { throw "upload failed ($LASTEXITCODE)" }
curl.exe -fsS -T "$($zip.FullName).sha256" "http://10.0.2.2:8080/_toolchain/$($zip.Name).sha256"
if ($LASTEXITCODE -ne 0) { throw "upload of the checksum failed ($LASTEXITCODE)" }
Write-Output "uploaded in $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"
