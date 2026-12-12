"""Smoke-test a signed WuDesk install on a disposable English/Chinese Android emulator."""
import argparse
from pathlib import Path
import re
import subprocess
import time
import xml.etree.ElementTree as ET

PACKAGE = "io.github.wuzzz.crossdeskmesh"
HOME = "cn.crossdesk.mobile.MainActivity"
VPN = "com.tailscale.ipn.MainActivity"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial", help="Explicit emulator serial (never a physical device)")
    parser.add_argument("--screenshot", type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r"emulator-\d+", args.serial):
        parser.error("Use a disposable emulator")
    adb = ["adb", "-s", args.serial]

    def shell(*cmd):
        return subprocess.check_output([*adb, "shell", *cmd], text=True, timeout=20)

    def wait_activity(name):
        deadline = time.monotonic() + 25
        while time.monotonic() < deadline:
            activities = shell("dumpsys", "activity", "activities")
            if any("ResumedActivity" in line and PACKAGE + "/" + name in line
                   for line in activities.splitlines()):
                print("Resumed", name, flush=True)
                return
            time.sleep(.4)
        raise RuntimeError("Did not resume " + name)

    def controls():
        shell("uiautomator", "dump", "/data/local/tmp/wudesk-home.xml")
        root = ET.fromstring(shell("cat", "/data/local/tmp/wudesk-home.xml"))
        return {n.get("text"): n for n in root.iter("node") if n.get("package") == PACKAGE}

    def tap(node):
        x1, y1, x2, y2 = map(int, re.findall(r"\d+", node.get("bounds")))
        shell("input", "tap", str((x1 + x2) // 2), str((y1 + y2) // 2))

    assert shell("getprop", "ro.kernel.qemu").strip() == "1"
    command = ("-a", "android.intent.action.MAIN", "-c", "android.intent.category.LAUNCHER", "-p", PACKAGE)
    component = shell("cmd", "package", "resolve-activity", "--brief", *command).strip().splitlines()[-1]
    assert component == PACKAGE + "/cn.crossdesk.mobile.WuDeskLauncher", component
    shell("am", "force-stop", PACKAGE)
    shell("am", "start", *command[:-2], "-n", component)
    wait_activity(HOME)
    nodes = controls()
    # Exercise the offline home without accepting a policy or signing into a VPN.
    for choice in ("暂不同意", "Not now"):
        if choice in nodes:
            tap(nodes[choice])
            nodes = controls()
            break
    for labels in (("远程桌面", "Remote Desktop"), ("最近连接", "Recent connections"),
                   ("连接", "Connect"), ("Tailscale",)):
        assert any(label in nodes for label in labels), labels
    assert any(n.get("class") == "android.widget.EditText" for n in nodes.values())
    def bounds(node):
        return tuple(map(int, re.findall(r"\d+", node.get("bounds"))))

    # Keep both actions under the full-width address field, away from the switch.
    picker = bounds(nodes["Tailscale"])
    field = bounds(next(n for n in nodes.values() if n.get("class") == "android.widget.EditText"))
    connect = bounds(nodes.get("连接", nodes.get("Connect")))
    switch = bounds(nodes.get("仅观看", nodes.get("View only")))
    left, right = sorted((picker, connect))
    assert switch[3] < field[1] and field[3] < min(picker[1], connect[1]), (picker, switch, field, connect)
    assert left[2] < right[0] and left[1] == right[1], (left, right)
    assert left[0] == field[0] and right[2] == field[2], (left, field, right)
    if args.screenshot:
        args.screenshot.write_bytes(subprocess.check_output([*adb, "exec-out", "screencap", "-p"], timeout=15))
    tap(nodes["Tailscale"])
    wait_activity(VPN)
    shell("input", "keyevent", "KEYCODE_BACK")
    wait_activity(HOME)
    print("Remote home, optional Tailscale and return navigation verified")


if __name__ == "__main__":
    main()
