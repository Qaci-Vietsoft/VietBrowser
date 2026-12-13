# Puts a staged build (fork/scripts/winvm.py stage-build) at C:\vb\src in the
# VietBrowser Windows test VM: the output folder at C:\vb\src\out\<config>
# and the source files the tests read, at their places under C:\vb\src.
#
#   fork/scripts/winvm.py job unpack-build --file tools/windows-vm/guest/unpack-build.ps1

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$config = 'win-dev'
$tar = "C:\vb\downloads\$config.tar"
New-Item -ItemType Directory -Force C:\vb\downloads | Out-Null

$started = Get-Date
curl.exe -fsS -o $tar "http://10.0.2.2:8080/_builds/$config.tar"
if ($LASTEXITCODE -ne 0) { throw "download failed ($LASTEXITCODE)" }
$size = [math]::Round((Get-Item $tar).Length / 1GB, 2)
Write-Output "downloaded $config.tar, $size GB, $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"

if (Test-Path C:\vb\src) { Remove-Item -Recurse -Force C:\vb\src }
$started = Get-Date
tar.exe -x -f $tar -C C:\vb
if ($LASTEXITCODE -ne 0) { throw "tar failed ($LASTEXITCODE)" }
Remove-Item $tar
$count = (Get-ChildItem -Recurse -File C:\vb\src | Measure-Object).Count
Write-Output "unpacked $count files to C:\vb\src, $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"
Get-ChildItem "C:\vb\src\out\$config\*.exe" | ForEach-Object {
  "  $($_.Name)  $([math]::Round($_.Length / 1MB, 1)) MB  $($_.VersionInfo.ProductName) $($_.VersionInfo.ProductVersion)"
}
