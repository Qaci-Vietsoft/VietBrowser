# Fills in the folder dialog that VietBrowser's "Load unpacked" opens, as a
# user does: puts the folder in the dialog's "Folder:" box and presses
# "Select Folder". Must run in the desktop session, while the dialog is open.
#
# Run by fork/scripts/profile_carryover_check.py on the Windows VM
# (tools/windows-vm/guest/program-name-check.ps1; rebrand-addresses-and-program-name
# task 4.4):
#
#   powershell -File fill-folder-dialog.ps1 -Path C:\folder -Program C:\...\vietbrowser.exe
#
# UI Automation finds the dialog: Chromium shows Windows' file dialogs from a
# utility process of the same program, as a child of the browser's window.
# Its "Folder:" box (control id 1152) and buttons are classic Windows
# controls, which UI Automation lists without their text or click actions, so
# the box gets its text with WM_SETTEXT and the dialog its OK with WM_COMMAND,
# as a click on "Select Folder" sends it.

param(
  [Parameter(Mandatory = $true)] [string] $Path,
  [Parameter(Mandatory = $true)] [string] $Program,
  [int] $TimeoutSeconds = 30
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
Add-Type -Namespace VietBrowserCheck -Name User32 -MemberDefinition @'
[DllImport("user32.dll", CharSet = CharSet.Unicode)]
public static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, string lParam);
[DllImport("user32.dll")]
public static extern bool PostMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll")]
public static extern bool IsWindow(IntPtr window);
'@
$WM_SETTEXT, $WM_COMMAND, $IDOK = 0x000C, 0x0111, 1
$AE = [System.Windows.Automation.AutomationElement]
$Scope = [System.Windows.Automation.TreeScope]

function Condition($property, $value) {
  New-Object System.Windows.Automation.PropertyCondition($property, $value)
}

function Program-Processes {
  @(Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -eq $Program } |
    ForEach-Object { [int] $_.ProcessId })
}

# The dialog: a window of class #32770, in a process of the program, with a
# "Folder:" box (control id 1152). Top-level, or a child of the browser's window.
function Find-Dialog {
  $ids = Program-Processes
  $folderBox = Condition $AE::AutomationIdProperty '1152'
  foreach ($window in $AE::RootElement.FindAll($Scope::Children, [System.Windows.Automation.Condition]::TrueCondition)) {
    if ($ids -notcontains $window.Current.ProcessId) { continue }
    $candidates = @($window) + @($window.FindAll($Scope::Children, (Condition $AE::ClassNameProperty '#32770')))
    foreach ($candidate in $candidates) {
      if ($candidate.Current.ClassName -eq '#32770' -and $ids -contains $candidate.Current.ProcessId -and
          $candidate.FindFirst($Scope::Children, $folderBox)) {
        return $candidate
      }
    }
  }
  return $null
}

$deadline = (Get-Date).AddSeconds($TimeoutSeconds)
$dialog = $null
while (-not $dialog -and (Get-Date) -lt $deadline) {
  $dialog = Find-Dialog
  if (-not $dialog) { Start-Sleep -Milliseconds 300 }
}
if (-not $dialog) { throw "no folder dialog of $Program after $TimeoutSeconds s" }
$dialogWindow = [IntPtr] $dialog.Current.NativeWindowHandle
$box = $dialog.FindFirst($Scope::Children, (Condition $AE::AutomationIdProperty '1152'))
$label = $dialog.FindFirst($Scope::Children, (Condition $AE::AutomationIdProperty '1090'))
$button = $dialog.FindFirst($Scope::Children, (Condition $AE::AutomationIdProperty '1'))
Write-Output ("dialog '$($dialog.Current.Name)' (process $($dialog.Current.ProcessId)); " +
  "box '$($label.Current.Name)'; button '$($button.Current.Name)'")

[void] [VietBrowserCheck.User32]::SendMessage([IntPtr] $box.Current.NativeWindowHandle, $WM_SETTEXT, [IntPtr]::Zero, $Path)
Write-Output "folder box: $Path"

# OK, as a click on "Select Folder" sends it. The dialog may first open the
# typed folder and close on the next OK, so send it until the dialog closes.
for ($press = 1; $press -le 3 -and [VietBrowserCheck.User32]::IsWindow($dialogWindow); $press++) {
  Write-Output "OK $press"
  [void] [VietBrowserCheck.User32]::PostMessage($dialogWindow, $WM_COMMAND, [IntPtr] $IDOK,
    [IntPtr] $button.Current.NativeWindowHandle)
  $wait = (Get-Date).AddSeconds(3)
  while ([VietBrowserCheck.User32]::IsWindow($dialogWindow) -and (Get-Date) -lt $wait) { Start-Sleep -Milliseconds 200 }
}
if ([VietBrowserCheck.User32]::IsWindow($dialogWindow)) { throw 'the folder dialog is still open' }
Write-Output 'the dialog closed'
