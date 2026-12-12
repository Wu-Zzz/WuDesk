"""Build CrossDesk Mesh from this checkout with the pinned Tailscale daemon and CLI."""
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

if __package__:
    from .transport.policy import relay_digest, render
else:
    from transport.policy import relay_digest, render

MESH = Path(__file__).resolve().parent
DESK = MESH.parent
WORK = DESK / "build/mesh"
DIST = DESK / "dist"
PAYLOAD = WORK / "payload"
TS_REV = "cbc74fe48ef1b1649f69a4d9a602319427e25102"
TS = WORK / ("tailscale-" + TS_REV)
WINTUN_SHA = "07c256185d6ee3652e09fa55c0b673e2624b565e02c4b9091c79ca7d2f24ef51"


def run(*args, cwd=None, env=None):
    subprocess.run([str(a) for a in args], cwd=cwd, check=True, env=env)


def checkout_tailscale():
    if not TS.exists():
        with tempfile.TemporaryDirectory(dir=WORK) as tmp:
            clone = Path(tmp) / "src"
            run("git", "clone", "--depth=1", "--branch", "v1.104.7",
                "https://github.com/tailscale/tailscale.git", clone)
            clone.rename(TS)
    actual = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=TS, text=True).strip()
    if actual != TS_REV:
        raise RuntimeError(f"{TS}: expected {TS_REV}, found {actual}")


def daemon_route_sources(windows):
    # Only affect the bundled tailscaled. Keep proxy-assigned fake DNS addresses
    # on their original route. Reuse Tailscale's route-change invalidation.
    policy = Path("net/netns/wudesk_route.go")
    mapping = {}

    def replace(path, target):
        # Go may retain the logical PWD (/tmp) or resolve it (/private/tmp).
        for name in {path.absolute(), path.resolve()}:
            mapping[str(name)] = str(target.resolve())

    replace(TS / policy, MESH / "packaging" / policy.name)
    proxy = Path("net/tshttpproxy") / ("wudesk_proxy_windows.go" if windows else "system_proxy_darwin.go")
    replace(TS / proxy, MESH / "packaging" / proxy.name)

    def patch(name, changes):
        text = (TS / name).read_text()
        for old, new in changes:
            if text.count(old) != 1:
                raise RuntimeError(f"Review pinned Tailscale route selection in {name}")
            text = text.replace(old, new)
        dest = WORK / "route-overlay" / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(text)
        replace(TS / name, dest)

    # Backport the nil TLS config guard in the Android-pinned Tailscale tree.
    # When HTTP/2 is off a cloned default transport may have no TLS config.
    patch("net/netutil/netutil.go", [
        ('"bufio"', '"bufio"\n\t"crypto/tls"'),
        ("func NewDefaultTransport() *http.Transport {", """func NewDefaultTransport() *http.Transport {
    tr := newDefaultTransport()
    if tr.TLSClientConfig == nil {
        tr.TLSClientConfig = &tls.Config{}
    }
    return tr
}

func newDefaultTransport() *http.Transport {"""),
    ])

    if windows:
        patch("net/netmon/interfaces_windows.go", [
            ("var bestIface *winipcfg.IPAdapterAddresses", """var bestIface *winipcfg.IPAdapterAddresses
    var bestProxy bool"""),
            ("if metric < bestMetric {", """name := strings.ToLower(iface.FriendlyName() + " " + iface.Description())
        proxy := strings.Contains(name, "mihomo") || strings.Contains(name, "clash")
        if bestIface == nil || (bestProxy && !proxy) || (bestProxy == proxy && metric < bestMetric) {
            bestProxy = proxy"""),
        ])
        patch("net/netns/netns_windows.go", [
            ("if canV4 {\n\t\tif err := bindSocket4", """if wuSyntheticTarget(address) {
        // Let the system route this synthetic destination to its local DNS proxy.
        return nil
    }
    if defIfaceIdxV4 != 0 && ifaceIdxV4 != defIfaceIdxV4 && wuProxyTunnel(int(ifaceIdxV4)) {
        ifaceIdxV4 = defIfaceIdxV4
    }
    if defIfaceIdxV6 != 0 && ifaceIdxV6 != defIfaceIdxV6 && wuProxyTunnel(int(ifaceIdxV6)) {
        ifaceIdxV6 = defIfaceIdxV6
    }
    if canV4 {
        if err := bindSocket4"""),
        ])
    else:
        patch("net/netns/netns_darwin.go", [
            ("if len(rm.Addrs) < unix.RTAX_GATEWAY {", """if rm.Index > 0 {
            return rm.Index, nil
        }
        if len(rm.Addrs) <= unix.RTAX_GATEWAY {"""),
            ("if isLocalhost(address) {", "if isLocalhost(address) || wuSyntheticTarget(address) {"),
            ("if err2 == nil && tsif != nil && tsif.Index == idx {",
             """if wuProxyTunnel(idx) {
        if fallback, e := defaultIdx(); e == nil && fallback > 0 && !wuProxyTunnel(fallback) {
            return fallback, nil
        }
    }
    if err2 == nil && tsif != nil && tsif.Index == idx {"""),
        ])
    mapping.update(render(TS, WORK / "route-overlay", relay_digest()))
    return mapping


def network_overlay(windows):
    overlay = WORK / ("windows-proxy.json" if windows else "mac-route.json")
    overlay.write_text(json.dumps({"Replace": daemon_route_sources(windows)}))
    return overlay


def network_payload(windows):
    PAYLOAD.mkdir(exist_ok=True)
    suffix = ".exe" if windows else ""
    for binary in ("tailscale", "tailscaled"):
        flags = ["-trimpath"]
        if binary == "tailscaled":
            overlay = network_overlay(windows)
            flags.append("-overlay=" + str(overlay))
        executable = PAYLOAD / (binary + suffix)
        run("go", "build", *flags, "-o", executable, "./cmd/" + binary, cwd=TS)
        if binary == "tailscaled":
            data = executable.read_bytes()
            if b"wudesk-path-recovery" not in data or relay_digest().encode() not in data:
                raise RuntimeError("The bundled daemon was built without the requested relay policy")
    shutil.copyfile(TS / "LICENSE", PAYLOAD / "Tailscale-LICENSE.txt")
    if windows:
        archive = WORK / "wintun-0.14.1.zip"
        if not archive.exists() or hashlib.sha256(archive.read_bytes()).hexdigest() != WINTUN_SHA:
            with urllib.request.urlopen("https://www.wintun.net/builds/wintun-0.14.1.zip", timeout=60) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != WINTUN_SHA:
                raise RuntimeError("Wintun archive checksum mismatch")
            archive.write_bytes(data)
        with zipfile.ZipFile(archive) as zipped:
            for item, name in [("wintun/bin/amd64/wintun.dll", "wintun.dll"),
                               ("wintun/LICENSE.txt", "Wintun-LICENSE.txt")]:
                (PAYLOAD / name).write_bytes(zipped.read(item))
        shutil.copy2(MESH / "packaging/windows-network.ps1", PAYLOAD)


def mac_package(version):
    with tempfile.TemporaryDirectory(dir=WORK) as temp:
        staging = Path(temp)
        payload = staging / "payload"
        helpers = payload / "Library/PrivilegedHelperTools/CrossDeskMesh"
        daemons = payload / "Library/LaunchDaemons"
        scripts = staging / "scripts"
        for d in (helpers, daemons, scripts):
            d.mkdir(parents=True)
        for name in ("tailscale", "tailscaled", "Tailscale-LICENSE.txt"):
            shutil.copy2(PAYLOAD / name, helpers / name)
        shutil.copy2(MESH / "packaging/mac-network-service", helpers)
        identity = os.environ.get("CROSSDESK_MACOS_SIGN_IDENTITY")
        if identity and identity != "-":
            for name in ("tailscale", "tailscaled"):
                run("codesign", "--force", "--options", "runtime", "--timestamp",
                    "--sign", identity, helpers / name)
        shutil.copyfile(MESH / "packaging/mac-launch.plist", daemons / "local.crossdesk.mesh.plist")
        shutil.copy2(MESH / "packaging/mac-postinstall", scripts / "postinstall")
        (scripts / "postinstall").chmod(0o755)
        run("pkgbuild", "--root", payload, "--scripts", scripts, "--ownership", "recommended",
            "--identifier", "local.crossdesk.mesh.network", "--version", version, staging / "network.pkg")
        env = dict(os.environ, CROSSDESK_MESH_NETWORK_PKG=str(staging / "network.pkg"))
        run("bash", DESK / "apps/desktop/scripts/macos/pkg_arm64.sh", version, cwd=DESK, env=env)
        shutil.copy2(DESK / f"crossdesk-macos-arm64-{version}.pkg", DIST / "WuDesk-macOS-arm64.pkg")


def build():
    host = platform.system()
    windows = host == "Windows"
    if (windows and platform.machine().lower() not in ("amd64", "x86_64")) or (
        not windows and (host, platform.machine()) != ("Darwin", "arm64")):
        raise RuntimeError("Use an Apple Silicon Mac or an x64 Windows build machine.")
    for exe in ("git", "go", "xmake"):
        if not shutil.which(exe):
            raise RuntimeError(f"Missing build tool: {exe}")
    version = json.loads((MESH / "version.json").read_text(encoding="utf-8"))["version"]
    if not windows:
        # Apply to all CMake/Cargo dependencies as well as the application.
        os.environ["MACOSX_DEPLOYMENT_TARGET"] = "14.0"
    WORK.mkdir(parents=True, exist_ok=True)
    DIST.mkdir(exist_ok=True)
    run("git", "submodule", "update", "--init", "--recursive", cwd=DESK)
    if not windows:
        recipe = DESK / "deps/submodules/minirtc/thirdparty/glib/xmake.lua"
        source = recipe.read_text()
        marker = "wudesk_macos_pipe_revision"
        legacy_hook = """    before_install("macosx", function (package)
        -- New SDK link probes find pipe2 although macOS 14/15 do not provide it.
        -- GLib already implements pipe + fcntl when this feature is unavailable.
        io.replace("meson.build", "if cc.has_function(f)",
            "if f != 'pipe2' and cc.has_function(f)", {plain = true})
    end)
"""
        source = source.replace(legacy_hook, "")
        if marker not in source:
            source = source.replace('package("glib")', '''package("glib")
    if is_plat("macosx") then
        add_configs("wudesk_macos_pipe_revision", {default = "1", type = "string", readonly = true})
    end''', 1)
        guard = "        -- WuDesk: GLib must use pipe/fcntl on older macOS."
        if guard not in source:
            install = '    on_install("windows", "macosx", "iphoneos", "linux", "cross", "mingw", "android", "harmony", function (package)\n'
            if source.count(install) != 1:
                raise RuntimeError("Unexpected GLib install recipe")
            source = source.replace(install, install + guard + """
        if package:is_plat("macosx") then
            io.replace("meson.build", "if cc.has_function(f)",
                "if f != 'pipe2' and cc.has_function(f)", {plain = true})
        end
""", 1)
        recipe.write_text(source)
    checkout_tailscale()
    network_payload(windows)
    key = (MESH / "packaging/update-public-key.hex").read_text().strip()
    if len(key) != 64 or any(c not in "0123456789abcdef" for c in key):
        raise ValueError("Missing or invalid WuDesk update public key")
    flags = ["--USE_CUDA=false", "--CROSSDESK_VERSION=" + version,
             "--CROSSDESK_UPDATE_PUBLIC_KEY=" + key]
    if not windows:
        flags.append("--target_minver=14.0")
    run("xmake", "f", "-y", *flags, cwd=DESK)
    run("xmake", "b", "-vy", "crossdesk", cwd=DESK)
    if windows:
        scripts = DESK / "apps/desktop/scripts/windows"
        run("powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", scripts / "pkg_x64.ps1", version, "-Mesh", cwd=DESK)
        shutil.copy2(scripts / f"crossdesk-win-x64-{version}.exe", DIST / "WuDesk-Windows-x64.exe")
    else:
        mac_package(version)


if __name__ == "__main__":
    try:
        build()
    except (OSError, subprocess.CalledProcessError, RuntimeError) as error:
        sys.exit(str(error))
