# Which interface language the installed VietBrowser picks on a first run,
# from Windows' own language settings
# (localization/first-run-language-from-the-operating-system, Windows form).
#
# Run in the desktop session after `winvm.py smoke` (which installs the build
# and puts smoke_test.py in C:\vb\smoke):
#
#   winvm.py job ui-language --file tools/windows-vm/guest/ui-language-check.ps1 --interactive
#
# It starts the browser through ChromeDriver with a new profile, opens
# chrome://version and reports the page's language (Chromium's pages are
# written in the interface language) and the Accept-Language list. The
# ChromeDriver log shows the browser's command line: the check is valid only
# if it has no --lang. The report goes to exchange/_results/ui-language.json.

$ErrorActionPreference = 'Stop'
$smoke = 'C:\vb\smoke'
$work = 'C:\vb\ui-language'
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force $work | Out-Null

$entry = Get-ChildItem 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall' |
  ForEach-Object { Get-ItemProperty $_.PSPath } |
  Where-Object { $_.DisplayIcon -like '*vietbrowser.exe*' } | Select-Object -First 1
if (-not $entry) { throw 'VietBrowser is not installed: run winvm.py smoke first' }
$browser = Join-Path $entry.InstallLocation 'vietbrowser.exe'

Write-Output "Windows display language override: $((Get-WinUILanguageOverride).Name)"
Write-Output "Windows user languages: $((Get-WinUserLanguageList).LanguageTag -join ', ')"
Write-Output "current UI culture: $([System.Globalization.CultureInfo]::CurrentUICulture.Name)"

$check = @'
import json, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, r"C:\vb\smoke")
import smoke_test as st

browser, chromedriver, work = sys.argv[1], sys.argv[2], Path(sys.argv[3])
log = work / "chromedriver.log"
port = st.free_port()
driver = subprocess.Popen([chromedriver, f"--port={port}", f"--log-path={log}", "--verbose"],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
report = {}
try:
    wd = st.WebDriver(port)
    wd.wait_ready(30)
    profile = Path(tempfile.mkdtemp(dir=work))
    result = wd.call("POST", "/session", {"capabilities": {"alwaysMatch": {
        "browserName": "chrome",
        "goog:chromeOptions": {"binary": browser, "args": [
            f"--user-data-dir={profile}", "--no-first-run", "--no-default-browser-check"]},
    }}}, timeout=120)
    wd.session = result["sessionId"]
    wd.call("POST", "/session/{session}/url", {"url": "chrome://version"})
    page = wd.call("POST", "/session/{session}/execute/sync", {"script":
        "return {lang: document.documentElement.lang, title: document.title,"
        " languages: navigator.languages}", "args": []})
    report.update(page)
    wd.call("DELETE", "/session/{session}")
finally:
    driver.terminate()
    driver.wait(10)
launch = [line for line in log.read_text(encoding="utf-8", errors="replace").splitlines()
          if "Launching chrome" in line]
report["launch"] = launch[0][-600:] if launch else ""
report["lang_switch_in_launch"] = "--lang" in report["launch"]
print(json.dumps(report, ensure_ascii=False, indent=1))
'@
Set-Content -Encoding UTF8 -Path "$work\check.py" -Value $check

$ErrorActionPreference = 'Continue'
cmd.exe /c "C:\vb\python\python.exe -I -X utf8 $work\check.py `"$browser`" C:\vb\src\out\win-dev\chromedriver.exe $work > $work\report.json"
$code = $LASTEXITCODE
Get-Content -Encoding UTF8 "$work\report.json"
curl.exe -fsS -T "$work\report.json" http://10.0.2.2:8080/_results/ui-language.json
Write-Output "check.py: exit $code"
exit $code
