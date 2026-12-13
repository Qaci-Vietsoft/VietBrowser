# Installs the Vietnamese language pack on the test machine (tools/windows-vm).
#
# The interface-language tests (vietbrowser_browser_tests) give the browser
# the system's preferred UI languages through the thread's list
# (SetThreadPreferredUILanguages), which Chromium reads at start-up. Windows
# leaves Vietnamese out of that list unless its language pack is installed.
# Installing the pack does not change the display language of any account.
# Idempotent: does nothing when the pack is installed.
$ErrorActionPreference = 'Stop'
$started = Get-Date
$installed = Get-InstalledLanguage | Where-Object { $_.LanguageId -eq 'vi-VN' }
if ($installed) {
  Write-Host "vi-VN already installed: $($installed.LanguagePacks)"
} else {
  Write-Host 'Installing vi-VN (from Windows Update)...'
  Install-Language -Language vi-VN | Out-String | Write-Host
}
Get-InstalledLanguage | Out-String | Write-Host
Write-Host ("install-vietnamese: {0:N0} s" -f ((Get-Date) - $started).TotalSeconds)
