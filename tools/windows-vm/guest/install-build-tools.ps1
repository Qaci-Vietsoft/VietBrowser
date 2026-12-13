# Installs what Chromium's Windows build needs from Microsoft, in the
# VietBrowser Windows test VM, to package the toolchain for the Linux cross
# build (docs/windows_build_instructions.md in the Chromium checkout):
#
# - Visual Studio 2026 Build Tools: the C++ workload with ATL/MFC and the
#   ARM64 tools, the components Chromium's instructions list.
# - Windows SDK 10.0.28000.2270, with the Debugging Tools (Chromium asks for
#   Debugging Tools 10.0.26100.3323 or newer).
# - Python, to run depot_tools' package_from_installed.py.
#
# Every installer is checked for a valid Authenticode signature from its
# publisher before it runs. Run as a job:
#   fork/scripts/winvm.py job install-build-tools --file tools/windows-vm/guest/install-build-tools.ps1

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$downloads = 'C:\vb\downloads'
New-Item -ItemType Directory -Force $downloads, C:\vb\logs | Out-Null

function Get-Installer([string]$Url, [string]$Name, [string]$Publisher) {
  $path = Join-Path $downloads $Name
  $started = Get-Date
  curl.exe -fsSL --retry 3 -o $path $Url
  if ($LASTEXITCODE -ne 0) { throw "download failed ($LASTEXITCODE): $Url" }
  $signature = Get-AuthenticodeSignature $path
  if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch $Publisher) {
    throw "$Name is not signed by $Publisher ($($signature.Status), $($signature.SignerCertificate.Subject))"
  }
  $size = [math]::Round((Get-Item $path).Length / 1MB, 1)
  $seconds = [math]::Round(((Get-Date) - $started).TotalSeconds)
  # Write-Host: anything written to the output stream would be returned too.
  Write-Host "downloaded $Name, $size MB, $seconds s, signed: $($signature.SignerCertificate.Subject)"
  return $path
}

function Invoke-Installer([string]$Path, [string]$Arguments, [string]$What) {
  $started = Get-Date
  $process = Start-Process -FilePath $Path -ArgumentList $Arguments -Wait -PassThru
  $seconds = [math]::Round(((Get-Date) - $started).TotalSeconds)
  Write-Host "$What exit $($process.ExitCode), $seconds s"
  # 3010: done, a restart is needed to finish.
  if ($process.ExitCode -ne 0 -and $process.ExitCode -ne 3010) {
    throw "$What failed with exit code $($process.ExitCode)"
  }
}

# Each part is skipped when it is already installed, so the job can be run again
# after an interruption.
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$kitsKey = 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots'

# Visual Studio 2026 Build Tools (version 18, Stable channel).
$components = 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
  'Microsoft.VisualStudio.Component.VC.ATLMFC',
  'Microsoft.VisualStudio.Component.VC.Tools.ARM64',
  'Microsoft.VisualStudio.Component.VC.MFC.ARM64'
$installed = if (Test-Path $vswhere) {
  & $vswhere -products * -version '[18.0,19.0)' -requires $components -property installationPath
}
if ($installed) {
  Write-Output "Build Tools already installed, with the needed components: $installed"
} else {
  $vs = Get-Installer 'https://aka.ms/vs/18/stable/vs_buildtools.exe' 'vs_buildtools.exe' 'O=Microsoft Corporation'
  Invoke-Installer $vs (@(
      '--quiet', '--wait', '--norestart', '--nocache',
      '--add', 'Microsoft.VisualStudio.Workload.VCTools',
      '--add', 'Microsoft.VisualStudio.Component.VC.ATLMFC',
      '--add', 'Microsoft.VisualStudio.Component.VC.Tools.ARM64',
      '--add', 'Microsoft.VisualStudio.Component.VC.MFC.ARM64',
      '--includeRecommended') -join ' ') 'Visual Studio Build Tools'
}

# Windows SDK 10.0.28000.2270 (learn.microsoft.com/windows/apps/windows-sdk/downloads),
# all features, the Debugging Tools among them.
$kits = (Get-ItemProperty $kitsKey -ErrorAction SilentlyContinue).KitsRoot10
if ($kits -and (Test-Path (Join-Path $kits 'Include\10.0.28000.0\um\windows.h')) -and
    (Test-Path (Join-Path $kits 'Debuggers\x64\cdb.exe'))) {
  Write-Output 'Windows SDK 10.0.28000 and the Debugging Tools already installed'
} else {
  $sdk = Get-Installer 'https://go.microsoft.com/fwlink/?linkid=2370315' 'winsdksetup-10.0.28000.2270.exe' 'O=Microsoft Corporation'
  Invoke-Installer $sdk '/features + /quiet /norestart /ceip off /log C:\vb\logs\winsdk.log' 'Windows SDK'
}

# Python for depot_tools' packaging script.
if (Test-Path C:\vb\python\python.exe) {
  Write-Output 'Python already installed'
} else {
  $python = Get-Installer 'https://www.python.org/ftp/python/3.13.1/python-3.13.1-amd64.exe' 'python-3.13.1-amd64.exe' 'O=Python Software Foundation'
  Invoke-Installer $python '/quiet InstallAllUsers=1 PrependPath=0 Include_test=0 Include_doc=0 Include_launcher=0 Include_tcltk=0 TargetDir=C:\vb\python' 'Python'
}

# What is installed now.
& $vswhere -products * -prerelease -format text |
  Select-String '^(displayName|installationVersion|installationPath|catalog_productLineVersion):'
$kits = (Get-ItemProperty $kitsKey).KitsRoot10
Write-Output "Windows Kits: $kits"
Get-ChildItem (Join-Path $kits 'Include') -Directory | ForEach-Object { "  SDK include: $($_.Name)" }
$cdb = Join-Path $kits 'Debuggers\x64\cdb.exe'
if (Test-Path $cdb) { Write-Output "  Debuggers: $((Get-Item $cdb).VersionInfo.FileVersion)" }
else { throw "Debugging Tools are missing ($cdb)" }
$vsPath = & $vswhere -products * -prerelease -latest -property installationPath
Get-ChildItem (Join-Path $vsPath 'VC\Tools\MSVC') -Directory | ForEach-Object { "  MSVC: $($_.Name)" }
if (Test-Path (Join-Path $vsPath 'DIA SDK')) { '  DIA SDK: present' } else { '  DIA SDK: missing' }
& C:\vb\python\python.exe --version
