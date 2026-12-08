"""Click Install update on a disposable Windows VM and verify the live release."""
import configparser
import ctypes
import json
import os
from pathlib import Path
import subprocess
import time
import winreg

from windows_login_ui import click, key, ImageGrab, np, RapidOCR, win32gui, win32con

if os.environ.get("GITHUB_ACTIONS") != "true" or os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted":
    raise RuntimeError("Use a disposable GitHub-hosted runner")
expected = json.loads(os.environ["WUDESK_MANIFEST"])["version"]
ctypes.windll.user32.SetProcessDPIAware()
subprocess.run([Path("previous/WuDesk-Windows-x64.exe").resolve(), "/S"], check=True, timeout=120)


def read_install(key):
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                        r"Software\Microsoft\Windows\CurrentVersion\Uninstall\WuDesk",
                        0, winreg.KEY_READ | winreg.KEY_WOW64_32KEY) as handle:
        return winreg.QueryValueEx(handle, key)[0]


previous = read_install("DisplayVersion").lstrip("v")
assert previous != expected
cache = Path(os.environ["LOCALAPPDATA"]) / "WuDesk/cache"
cache.mkdir(exist_ok=True, parents=True)
config = cache / "config.ini"
config.write_text(f"[Settings]\nlanguage=0\nconnection_mode=ip\nlast_presented_release={previous}\n", encoding="utf-8")
ocr = RapidOCR()
app = Path(read_install("InstallLocation")) / "WuDesk.exe"
subprocess.Popen([app])
for _ in range(60):
    window = win32gui.FindWindow(None, "WuDesk")
    if window and win32gui.IsWindowVisible(window):
        break
    time.sleep(1)
else:
    raise RuntimeError("No app window")
win32gui.ShowWindow(window, win32con.SW_RESTORE)
win32gui.SetForegroundWindow(window)
# The confirmation dialog also contains the heading 'Install update'.
# Click the lowest matching control, never the heading.
for confirmation in (False, True):
    for attempt in range(22):
        time.sleep(1)
        left, top, right, bottom = win32gui.GetWindowRect(window)
        image = ImageGrab.grab((left, top, right, bottom)).convert("RGB")
        rows, _ = ocr(np.array(image)[:, :, ::-1].copy())
        points = [(left + round(sum(x for x, _ in box) / 4), top + round(sum(y for _, y in box) / 4))
                  for box, label, _ in rows or [] if label.replace(" ", "") == "安装更新"]
        if confirmation:
            if points and any(label.replace(" ", "") == "取消" for _, label, _ in rows or []):
                key(win32con.VK_TAB)
                time.sleep(0.25)
                key(win32con.VK_RETURN)
                break
        elif points:
            click(max(points, key=lambda p: p[1]))
            break
    else:
        raise RuntimeError("Install update control not found")
for _ in range(240):
    time.sleep(1)
    if read_install("DisplayVersion").lstrip("v") != expected:
        continue
    if (cache / "last-update").exists():
        continue
    current = win32gui.FindWindow(None, "WuDesk")
    if current and win32gui.IsWindowVisible(current):
        break
else:
    raise RuntimeError("No completed upgrade and restarted window")
settings = configparser.ConfigParser(interpolation=None, strict=False)
settings.read(config, encoding="utf-8-sig")
assert settings["Settings"]["connection_mode"] == "ip"
print("Windows installed the public release from the UI, restarted and retained IP mode.")
