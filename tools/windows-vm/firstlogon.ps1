# First logon of the VietBrowser Windows test VM (tools/windows-vm).
# Run once by the unattended install, as the automatic-logon administrator.
#
# - WinRM over HTTP with Basic authentication, for fork/scripts/winvm.py. The
#   guest is reachable only from its container, through QEMU's user network
#   (which forwards port 5985); nothing on the LAN can connect.
# - Full administrator rights for that local account over WinRM
#   (LocalAccountTokenFilterPolicy), so installs work remotely.
# - No sleep, no screen lock, no automatic updates or restarts during test
#   runs. Windows Defender and the firewall stay on.
# - No account lockout. Each browser test starts with fresh local state, and
#   Chromium's password manager then checks whether the account has a blank
#   password by logging on with one (CheckBlankPasswordWithPrefs in
#   chrome/browser/password_manager/password_manager_util_win.cc). Every check
#   is a failed logon; Windows' default policy locks the account for 10
#   minutes after 10 of them, which shuts WinRM out during test runs.
# - C:\vbvm\ready.txt when done.

$ErrorActionPreference = 'Continue'
New-Item -ItemType Directory -Force C:\vbvm | Out-Null

Get-NetConnectionProfile | Set-NetConnectionProfile -NetworkCategory Private
Enable-PSRemoting -Force -SkipNetworkProfileCheck
winrm set winrm/config/service '@{AllowUnencrypted="true"}'
winrm set winrm/config/service/auth '@{Basic="true"}'
winrm set winrm/config/winrs '@{MaxMemoryPerShellMB="8192"}'
winrm set winrm/config '@{MaxTimeoutms="7200000"}'
New-NetFirewallRule -DisplayName 'VietBrowser VM WinRM' -Direction Inbound `
  -Protocol TCP -LocalPort 5985 -Action Allow -Profile Any | Out-Null
reg.exe add 'HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\System' `
  /v LocalAccountTokenFilterPolicy /t REG_DWORD /d 1 /f

powercfg.exe /change standby-timeout-ac 0
powercfg.exe /change monitor-timeout-ac 0
powercfg.exe /hibernate off
reg.exe add 'HKLM\SOFTWARE\Policies\Microsoft\Windows\Personalization' `
  /v NoLockScreen /t REG_DWORD /d 1 /f
reg.exe add 'HKLM\SOFTWARE\Policies\Microsoft\Windows\WindowsUpdate\AU' `
  /v NoAutoUpdate /t REG_DWORD /d 1 /f
reg.exe add 'HKLM\SOFTWARE\Policies\Microsoft\Windows\WindowsUpdate\AU' `
  /v NoAutoRebootWithLoggedOnUsers /t REG_DWORD /d 1 /f
net.exe accounts /lockoutthreshold:0

Set-Content -Path C:\vbvm\ready.txt -Value (Get-Date -Format o)
