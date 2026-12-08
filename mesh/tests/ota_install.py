"""Run the installed helpers on isolated CI machines, without user credentials."""
import configparser
import hashlib
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import tempfile
import time

if os.environ.get("GITHUB_ACTIONS") != "true" or os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted":
    raise RuntimeError("Use a disposable GitHub-hosted runner")
win = os.name == "nt"
platform = "windows-x64" if win else "macos-arm64"
manifest = json.loads(os.environ["WUDESK_MANIFEST"])
entry = manifest["downloads"][platform]
name = "WuDesk-Windows-x64.exe" if win else "WuDesk-macOS-arm64.pkg"
candidate = Path("candidate", name).resolve()
previous = Path("previous", name).resolve()
assert entry["filename"] == name and entry["version"] == manifest["version"]
assert hashlib.sha256(candidate.read_bytes()).hexdigest() == entry["sha256"]
if win:
    import winreg
    subprocess.run([previous, "/S"], check=True, timeout=120)
    reg = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\WuDesk"
    def read_registry(key):
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, reg, 0,
                            winreg.KEY_READ | winreg.KEY_WOW64_32KEY) as handle:
            return winreg.QueryValueEx(handle, key)[0]
    def version():
        return read_registry("DisplayVersion").lstrip("v")
    app = Path(read_registry("InstallLocation")) / "WuDesk.exe"
    helper = app.with_name("crossdesk_updater.exe")
    cache = Path(os.environ["LOCALAPPDATA"]) / "WuDesk/cache"
else:
    subprocess.run(["sudo", "installer", "-pkg", previous, "-target", "/"], check=True, timeout=120)
    app = Path("/Applications/WuDesk.app/Contents/MacOS/WuDesk")
    helper = app.with_name("crossdesk_updater")
    cache = Path.home() / ".cache/WuDesk"
    def version():
        return plistlib.loads((app.parents[1] / "Info.plist").read_bytes())["CFBundleShortVersionString"]

assert version() != manifest["version"] and helper.is_file()
cache.mkdir(parents=True, exist_ok=True)
config = cache / "config.ini"
config.write_text("[Settings]\nenable_ip_direct=true\nconnection_mode=ip\n", encoding="utf-8")
if win:
    # Match PrivateDirectory exactly, including the owner. Python's mkdtemp
    # also grants the current user an explicit ACE on recent Windows builds.
    import uuid
    job = Path(os.environ["ProgramData"]) / ("WuDesk-update-" + uuid.uuid4().hex)
    subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
                    "$ErrorActionPreference='Stop'; "
                    "$acl=New-Object System.Security.AccessControl.DirectorySecurity; "
                    "$acl.SetSecurityDescriptorSddlForm('O:BAG:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)'); "
                    "[IO.Directory]::CreateDirectory($env:OTA_JOB,$acl) | Out-Null; "
                    "(Get-Acl $env:OTA_JOB).Sddl"], env=dict(os.environ, OTA_JOB=str(job)), check=True)
else:
    job = Path(tempfile.mkdtemp()).resolve()
shutil.copyfile(candidate, job / name)
(job / "request.json").write_text(json.dumps(dict(
    application=str(app), envelope=json.dumps(entry["update"]), restart_arguments=[])), encoding="utf-8")
(cache / "last-update").write_text(str(job), encoding="utf-8")
if win:
    relocated = job / helper.name
    shutil.copy2(helper, relocated)
    proc = subprocess.Popen([relocated, "--coordinate", job])
else:
    # The hosted account authorizes installation with sudo. No simulated
    # password entry or changes to macOS authentication settings.
    proc = subprocess.Popen(["sudo", "-n", helper, "--install", job])
for _ in range(180):
    if (job / "ready").exists():
        break
    if proc.poll() is not None:
        result = job / "result.json"
        reason = json.loads(result.read_text()).get("error") if result.exists() else proc.returncode
        raise RuntimeError(f"Updater rejected candidate before installation: {reason}")
    time.sleep(0.5)
else:
    raise RuntimeError("No readiness receipt")
(job / "commit").touch()
if not win:
    (job / "coordinator-ready").touch()
assert proc.wait(timeout=240) == 0
assert version() == manifest["version"], "Installed version mismatch"
if not win:
    (job / "result.json").write_text('{"success":true}', encoding="utf-8")
    subprocess.run(["open", "-a", "/Applications/WuDesk.app"], check=True)
for _ in range(90):
    if (job / "started").is_file() and not (cache / "last-update").exists():
        break
    time.sleep(1)
else:
    raise RuntimeError("Updated GUI did not verify and acknowledge its startup")
settings = configparser.ConfigParser(interpolation=None, strict=False)
settings.read(config, encoding="utf-8-sig")
assert settings["Settings"]["connection_mode"] == "ip"
print(platform, version(), "signed installation, startup acknowledgement and IP preference passed")
