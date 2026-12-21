# The Health demo video (add-health-center): drives the staged VietBrowser
# (win-dev) through every Health feature with the real mouse and keyboard,
# while the host records the screen (tools/windows-vm/record_screen.py).
# Run in the desktop session, with nothing else running in the VM:
#
#   copy tools/windows-vm/guest/health-demo/* to exchange/_pages/health-demo/
#     (and anh01.jpg .. anh12.jpg, large photos for the browser's cache)
#   copy health_memory_pressure.py and health_demo_hog.py to exchange/_health/
#   winvm.py job health-demo --file tools/windows-vm/guest/health-demo.ps1 --interactive
#
# The pages come from the exchange server under a test name,
# demo.vietbrowser.test, which the script adds to Windows' hosts file for
# the run, so that no IP address shows on the screen. Buttons are
# found with Windows UI Automation, by their id in the page or their name,
# and clicked with the mouse. Real memory pressure comes from
# health_demo_hog.py. Each step's start (UTC) and caption go to
# exchange/_results/health-demo-steps.tsv, for the captions and the clips,
# and the mouse pointer's moves and clicks to health-demo-pointer.tsv: the
# screen dumps do not show the pointer, so the clips draw it from there.

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$out = 'C:\vb\src\out\win-dev'
$work = 'C:\vb\health-demo'
$site = 'http://demo.vietbrowser.test:8080/_pages/health-demo'
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force $work | Out-Null

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Input {
  public struct POINT { public int X; public int Y; }
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
  [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, int data, UIntPtr extra);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr window, int command);
  [DllImport("kernel32.dll")] public static extern IntPtr GetConsoleWindow();
}
'@
[Input]::SetProcessDPIAware() | Out-Null
# This job's console window stays out of the video.
[Input]::ShowWindow([Input]::GetConsoleWindow(), 6) | Out-Null
$AE = [System.Windows.Automation.AutomationElement]
$Scope = [System.Windows.Automation.TreeScope]

# --- Steps and captions --------------------------------------------------
$steps = New-Object System.Collections.Generic.List[string]
# A step with -Clip starts a new clip of that name; the others continue it.
function Step([string] $caption, [string] $Clip = '') {
  $steps.Add("$([DateTime]::UtcNow.ToString('o'))`t$Clip`t$caption")
  Write-Output "$([DateTime]::UtcNow.ToString('HH:mm:ss.fff')) $caption"
}

# --- Mouse and keyboard --------------------------------------------------
$pointer = New-Object System.Collections.Generic.List[string]
function Log-Pointer([string] $what, [int] $x, [int] $y) {
  $pointer.Add("$([DateTime]::UtcNow.ToString('o'))`t$what`t$x`t$y")
}
function Move-To([int] $x, [int] $y, [int] $ms = 700) {
  $p = New-Object Input+POINT
  [Input]::GetCursorPos([ref] $p) | Out-Null
  $count = [math]::Max(1, [int]($ms / 15))
  for ($i = 1; $i -le $count; $i++) {
    $t = 1 - [math]::Pow(1 - $i / $count, 3)
    $px = [int]($p.X + ($x - $p.X) * $t); $py = [int]($p.Y + ($y - $p.Y) * $t)
    [Input]::SetCursorPos($px, $py) | Out-Null
    Log-Pointer 'move' $px $py
    Start-Sleep -Milliseconds 15
  }
}
function Click-At([int] $x, [int] $y) {
  Move-To $x $y
  Start-Sleep -Milliseconds 250
  Log-Pointer 'click' $x $y
  [Input]::mouse_event(0x2, 0, 0, 0, [UIntPtr]::Zero)
  Start-Sleep -Milliseconds 80
  [Input]::mouse_event(0x4, 0, 0, 0, [UIntPtr]::Zero)
}
# Scrolls an element hidden in a scrolling area (the panel's middle) into
# view first.
function Center($element) {
  if ($element.Current.IsOffscreen) {
    try {
      $element.GetCurrentPattern([System.Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView()
      Start-Sleep -Milliseconds 600
    } catch { }
  }
  $r = $element.Current.BoundingRectangle
  return @([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2))
}
function Click-Element($element) { $c = Center $element; Click-At $c[0] $c[1] }
function Hover-Element($element) { $c = Center $element; Move-To $c[0] $c[1] }
function Wheel([int] $notches) { [Input]::mouse_event(0x800, 0, 0, -120 * $notches, [UIntPtr]::Zero) }
function Press([byte[]] $keys) {
  foreach ($k in $keys) { [Input]::keybd_event($k, 0, 0, [UIntPtr]::Zero) }
  Start-Sleep -Milliseconds 80
  [array]::Reverse($keys)
  foreach ($k in $keys) { [Input]::keybd_event($k, 0, 2, [UIntPtr]::Zero) }
  Start-Sleep -Milliseconds 300
}
$VK_ESC = 0x1B; $VK_CTRL = 0x11; $VK_TAB = 0x09; $VK_ALT = 0x12; $VK_F = 0x46; $VK_1 = 0x31

# --- Finding Chrome's elements -------------------------------------------
function Chrome-Windows {
  $ids = @(Get-Process vietbrowser -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })
  $class = New-Object System.Windows.Automation.PropertyCondition($AE::ClassNameProperty, 'Chrome_WidgetWin_1')
  return @($AE::RootElement.FindAll($Scope::Children, $class) |
           Where-Object { $ids -contains $_.Current.ProcessId })
}
# The first shown element with the page id $Id, or else whose name matches
# $Name (and whose control type is $Type, when given).
function Find-UI([string] $Id, [string] $Name, $Type, [int] $Timeout = 20) {
  $deadline = (Get-Date).AddSeconds($Timeout)
  do {
    foreach ($window in Chrome-Windows) {
      try {
        $found = @()
        if ($Id) {
          $condition = New-Object System.Windows.Automation.PropertyCondition($AE::AutomationIdProperty, $Id)
          $found += @($window.FindAll($Scope::Descendants, $condition))
        }
        if ($Name) {
          $condition = if ($Type) {
            New-Object System.Windows.Automation.PropertyCondition($AE::ControlTypeProperty, $Type)
          } else { [System.Windows.Automation.Condition]::TrueCondition }
          $found += @($window.FindAll($Scope::Descendants, $condition) |
                      Where-Object { $_.Current.Name -match $Name })
        }
        foreach ($element in $found) {
          if ($element.Current.BoundingRectangle.Width -gt 0) { return $element }
        }
      } catch { }
    }
    Start-Sleep -Milliseconds 300
  } while ((Get-Date) -lt $deadline)
  throw "not found: id '$Id', name '$Name'"
}
$Button = [System.Windows.Automation.ControlType]::Button
$MenuItem = [System.Windows.Automation.ControlType]::MenuItem
$TabItem = [System.Windows.Automation.ControlType]::TabItem
# The Health button stays in its place; its name gains the cause while it
# has the alert mark, so it is found once.
$script:healthAt = $null
function Health-At {
  if (-not $script:healthAt) { $script:healthAt = Center (Find-UI -Name '^Sức khỏe' -Type $Button) }
  return $script:healthAt
}
function Click-Health { $c = Health-At; Click-At $c[0] $c[1] }
function Hover-Health { $c = Health-At; Move-To $c[0] $c[1] }
# Opens the panel unless it is open.
function Ensure-Panel {
  try { Find-UI -Id 'heaviest' -Timeout 2 | Out-Null }
  catch { Click-Health; Find-UI -Id 'heaviest' | Out-Null }
}

# --- Memory pressure on demand -------------------------------------------
foreach ($file in 'health_memory_pressure.py', 'health_demo_hog.py') {
  curl.exe -fsS -o "$work\$file" "http://10.0.2.2:8080/_health/$file"
  if ($LASTEXITCODE -ne 0) { throw "could not fetch $file" }
}
$control = "$work\hog.txt"
Set-Content -Encoding ASCII $control 'none'
$hog = Start-Process -FilePath 'C:\vb\python\python.exe' -WindowStyle Hidden -PassThru `
  -ArgumentList '-I', "$work\health_demo_hog.py", $control
function Pressure([string] $word) { Set-Content -Encoding ASCII $control $word }

# --- The demo ------------------------------------------------------------
$pages = 'tin-tuc', 'thoi-tiet', 'bo-anh', 'tinh-toan', 'ban-do', 'tin-tuc' |
  ForEach-Object { "$site/$_.html" }
$hosts = "$env:SystemRoot\System32\drivers\etc\hosts"
$hostsBefore = [System.IO.File]::ReadAllText($hosts)
[System.IO.File]::AppendAllText($hosts, "`r`n10.0.2.2 demo.vietbrowser.test # health-demo`r`n")
$arguments = @("--user-data-dir=$work\profile", '--no-first-run', '--no-default-browser-check',
  '--lang=vi', '--start-maximized') + $pages
$failed = $null
$browser = Start-Process -FilePath "$out\vietbrowser.exe" -ArgumentList $arguments -PassThru
# Waits until a status line (the page's or the panel's) reads $text.
function Wait-Status([string] $text, [int] $seconds) {
  try { Find-UI -Name "^$([regex]::Escape($text))`$" -Timeout $seconds | Out-Null; return $true }
  catch { return $false }
}
try {
  Find-UI -Name 'Tin tức buổi sáng' -Type $TabItem -Timeout 60 | Out-Null
  Start-Sleep -Seconds 2
  Move-To 960 600 300
  Step 'Mở VietBrowser với 6 tab: tin tức (2 tab trùng nhau), thời tiết, ảnh, trang tính toán nặng, bản đồ tốn bộ nhớ' -Clip '01-mo-trinh-duyet'
  Start-Sleep -Seconds 4
  for ($i = 0; $i -lt 6; $i++) { Press @($VK_CTRL, $VK_TAB); Start-Sleep -Milliseconds 1300 }
  Press @($VK_CTRL, $VK_1)
  Start-Sleep -Seconds 4

  Step 'Nút Sức khỏe trên thanh công cụ: đưa chuột lên để xem tên, nhấn để mở bảng' -Clip '02-mo-bang-suc-khoe'
  Hover-Health
  Start-Sleep -Seconds 2
  Click-Health
  Find-UI -Id 'heaviest' | Out-Null
  Step 'Bảng Sức khỏe: tình trạng, máy tính (CPU, bộ nhớ, ổ đĩa), VietBrowser (CPU, bộ nhớ, đồ họa, mạng)'
  Start-Sleep -Seconds 7

  Step 'Các tab dùng nhiều nhất, xếp theo bộ nhớ: Bản đồ chi tiết đứng đầu' -Clip '03-tab-dung-nhieu-nhat'
  Hover-Element (Find-UI -Id 'heaviest')
  Start-Sleep -Seconds 4
  Step 'Xếp theo CPU: Trang tính toán nặng đứng đầu'
  Click-Element (Find-UI -Id 'order-cpu')
  Start-Sleep -Seconds 5
  Click-Element (Find-UI -Id 'order-memory')
  Start-Sleep -Seconds 2

  Step 'Cho một tab ngủ: tab Bản đồ chi tiết trả lại bộ nhớ' -Clip '04-cho-mot-tab-ngu'
  Click-Element (Find-UI -Name 'ngủ.*Bản đồ chi tiết|Bản đồ chi tiết.*ngủ' -Type $Button)
  Start-Sleep -Seconds 4
  Step 'Tab đã ngủ vẫn nằm trên dải tab, và tải lại khi được chọn'
  Hover-Element (Find-UI -Name 'Bản đồ chi tiết' -Type $TabItem)
  Start-Sleep -Seconds 4

  Step 'Đóng tab trùng: tab Tin tức buổi sáng thứ hai được đóng' -Clip '05-dong-tab-trung-va-hoan-tac'
  Ensure-Panel
  Click-Element (Find-UI -Id 'close-duplicates')
  Start-Sleep -Seconds 4
  Step 'Hoàn tác: mở lại tab vừa đóng, đúng chỗ cũ'
  Click-Element (Find-UI -Id 'undo')
  Start-Sleep -Seconds 4

  Step 'Xóa tệp lưu tạm: bảng hỏi lại và nói rõ những gì được giữ' -Clip '06-xoa-tep-luu-tam'
  Click-Element (Find-UI -Id 'clear-cache')
  Start-Sleep -Seconds 4
  Step 'Xác nhận xóa: ảnh và tệp lưu tạm được xóa'
  Click-Element (Find-UI -Id 'cache-clear')
  Start-Sleep -Seconds 4

  Step 'Cho các tab không dùng ngủ: mọi tab nền ngủ cùng lúc' -Clip '07-cho-cac-tab-khong-dung-ngu'
  Click-Element (Find-UI -Id 'sleep-inactive')
  Start-Sleep -Seconds 5

  Step 'Tiết kiệm bộ nhớ: bật, rồi tắt lại (máy ảo không có pin nên không có Tiết kiệm pin)' -Clip '08-tiet-kiem-bo-nho'
  Click-Element (Find-UI -Id 'memory-saver')
  Start-Sleep -Seconds 3
  Click-Element (Find-UI -Id 'memory-saver')
  Start-Sleep -Seconds 3

  Step 'Đóng bảng bằng phím Esc' -Clip '09-dong-bang-va-mo-tu-trinh-don'
  Press @($VK_ESC)
  Start-Sleep -Seconds 3

  Step 'Mở lại từ trình đơn: Công cụ khác > Sức khỏe trình duyệt'
  Press @($VK_ALT, $VK_F)
  Start-Sleep -Seconds 1
  Hover-Element (Find-UI -Name '^Công cụ khác' -Type $MenuItem)
  Start-Sleep -Seconds 2
  Click-Element (Find-UI -Name '^Sức khỏe trình duyệt' -Type $MenuItem)
  Find-UI -Id 'heaviest' | Out-Null
  Start-Sleep -Seconds 4

  Step 'Xem chi tiết: trang Sức khỏe đầy đủ, chrome://vietbrowser-health' -Clip '10-trang-suc-khoe-day-du'
  Click-Element (Find-UI -Id 'details')
  Start-Sleep -Seconds 6
  Move-To 960 640 500
  Step 'Trang đầy đủ: xu hướng ngắn, mọi tab và tiện ích, các phần khác của trình duyệt'
  for ($i = 0; $i -lt 4; $i++) { Wheel 3; Start-Sleep -Milliseconds 1500 }
  Start-Sleep -Seconds 3
  for ($i = 0; $i -lt 4; $i++) { Wheel -3; Start-Sleep -Milliseconds 600 }
  Start-Sleep -Seconds 3

  Step 'Máy thiếu bộ nhớ (một chương trình khác chiếm bộ nhớ): tình trạng chuyển sang Hơi chậm' -Clip '11-may-thieu-bo-nho-va-cham-do'
  Pressure 'moderate'
  if (-not (Wait-Status 'Hơi chậm' 90)) { throw 'the status did not become Hơi chậm' }
  Start-Sleep -Seconds 6
  Step 'Thiếu bộ nhớ nghiêm trọng: chờ Windows báo mức nghiêm trọng'
  Pressure 'critical'
  if (-not (Wait-Status 'Đang quá tải' 180)) { throw 'the status did not become Đang quá tải' }
  Step 'Đang quá tải: nút Sức khỏe hiện chấm đỏ, kể cả khi bảng đóng'
  Start-Sleep -Seconds 3
  # Windows gives memory back now and then, so the status can fall back
  # to Hơi chậm for a while, and the mark goes with it: hover while it is
  # overloaded, and once more if it fell back during the hover.
  if (-not (Wait-Status 'Đang quá tải' 120)) { throw 'the status left Đang quá tải' }
  Step 'Đưa chuột lên nút Sức khỏe: lý do hiện trong chú thích'
  for ($try = 1; ; $try++) {
    Hover-Health
    Start-Sleep -Seconds 4
    if ((Wait-Status 'Đang quá tải' 1) -or $try -ge 3) { break }
    Move-To 960 640 400
    if (-not (Wait-Status 'Đang quá tải' 120)) { throw 'the status left Đang quá tải' }
  }
  if (-not (Wait-Status 'Đang quá tải' 120)) { throw 'the status left Đang quá tải' }
  Step 'Mở bảng: chấm đỏ mất đi, bảng nói rõ lý do'
  Click-Health
  Start-Sleep -Seconds 6
  Step 'Bộ nhớ được trả lại: tình trạng trở về Ổn định'
  Pressure 'none'
  Wait-Status 'Ổn định' 60 | Out-Null
  Start-Sleep -Seconds 5
  Press @($VK_ESC)
  Step 'Hết'
  Start-Sleep -Seconds 3
} catch {
  $failed = $_
  Step "Lỗi: $($_.Exception.Message)"
} finally {
  Pressure 'quit'
  Start-Sleep -Seconds 1
  if (-not $hog.HasExited) { Stop-Process -Id $hog.Id -Force }
  Get-Process vietbrowser -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -like "$out\*" } | Stop-Process -Force
  [System.IO.File]::WriteAllText($hosts, $hostsBefore)
  $utf8 = New-Object System.Text.UTF8Encoding($false)
  [System.IO.File]::WriteAllLines("$work\health-demo-steps.tsv", $steps, $utf8)
  [System.IO.File]::WriteAllLines("$work\health-demo-pointer.tsv", $pointer, $utf8)
  foreach ($name in 'health-demo-steps.tsv', 'health-demo-pointer.tsv') {
    curl.exe -fsS -T "$work\$name" "http://10.0.2.2:8080/_results/$name"
  }
}
if ($failed) { Write-Output "failed: $failed"; exit 1 }
exit 0
