"""Apply the WuDesk data-path policy to the two pinned Tailscale versions."""
import json
import os
import tempfile
from pathlib import Path
import re
import shutil
import subprocess

HERE = Path(__file__).resolve().parent


def render(source, destination, digest):
    if digest and not re.fullmatch("[a-f0-9]{64}", digest):
        raise ValueError("Expected a SHA-256 digest of the authorized stable node ID")
    original = source / "wgengine/magicsock"
    output = destination / "wgengine/magicsock"
    output.mkdir(parents=True, exist_ok=True)
    names = ("derp.go", "magicsock.go", "endpoint.go", "relaymanager.go")
    files = {name: (original / name).read_text() for name in names}

    def change(name, before, after, count=1):
        if files[name].count(before) != count:
            raise ValueError(f"Review upstream {name} around {before[:70]!r}")
        files[name] = files[name].replace(before, after)

    def section(name, start, end, replacement):
        s = files[name]
        if s.count(start) != 1:
            raise ValueError(f"Unexpected anchor {start!r} in {name}")
        a = s.index(start)
        b = s.index(end, a)
        files[name] = s[:a] + replacement + s[b:]

    # Filter both directions, including the generic DERP write entry point.
    m, d, e, r = "magicsock.go", "derp.go", "endpoint.go", "relaymanager.go"
    change(m, "type Conn struct {", "type Conn struct {\n\twuPaths sync.Map // epAddr -> authorized node key")
    change(m, "ch := c.derpWriteChanForRegion(regionID, pubKey)", """if !isDisco || isGeneveEncap {
        return false, nil
    }
    ch := c.derpWriteChanForRegion(regionID, pubKey)""")
    change(d, '\t"tailscale.com/tstime/mono"\n', "")
    section(d, "var regionID tailcfg.DERPRegionID\n\tn, regionID = dm.n, dm.regionID",
            "ncopy := dm.copyBuf(b)", "n, regionID := dm.n, dm.regionID\n\t")
    section(d, "\tif c.onDERPRecv != nil && c.onDERPRecv(regionID, dm.src, b[:n]) {",
            "\n}", "\t// No WireGuard or application payload may enter through DERP.\n\treturn 0, nil")
    section(e, "\tif !udpAddr.ap.IsValid() && !derpAddr.IsValid() {",
            "\tvar err error", """    if !de.c.wuPathAllowed(udpAddr) {
        return errNoUDPOrDERP
    }
""")
    section(e, "\tif derpAddr.IsValid() {\n\t\tallOk := true", "\n\treturn err\n}", "")
    change(e, "udpAddr, derpAddr, startWGPing :=", "udpAddr, _, startWGPing :=")
    change(m, "if !c.havePrivateKey.Load() {", """if isGeneveEncap && (!src.vni.IsSet() || !c.wuPathAllowed(src)) {
        return false, false
    }
    if !c.havePrivateKey.Load() {""")

    # Both pins send a single handshake packet. The newer Android pin also
    # passes a flow index to its UDP writer and supports hybrid responses.
    multi = "sendUDPBatch(flow int," in files[m]
    flow = "flow" if multi else "0"
    # The first network map may have a peer but no usable addresses yet.
    # Probe only newly learned candidates while a handshake is outstanding.
    change(e, "newIpps = append(newIpps, ipp)", """newIpps = append(newIpps, ipp)
            if de.wuPending != nil {
                de.startDiscoPingLocked(epAddr{ap: ipp}, mono.Now(), pingDiscovery, 0, nil)
            }""")
    change(e, "// If for some reason this gets very large, do some cleanup.", """if de.wuPending != nil {
        de.startDiscoPingLocked(epAddr{ap: ep}, mono.Now(), pingDiscovery, 0, nil)
    }
    // If for some reason this gets very large, do some cleanup.""")
    change(e, "de.bestAddr = v", "de.bestAddr = v\n\tde.wuPathReadyLocked()")
    change(e, "de.expired = n.Expired()", """de.expired = n.Expired()
    if de.expired { de.wuCancelHandshakeLocked() }""")
    change(e, "func (de *endpoint) invalidateDiscoPathLocked() {",
           "func (de *endpoint) invalidateDiscoPathLocked() {\n\tde.wuCancelHandshakeLocked()")
    change(e, """de.lastSendAny = now
\tde.mu.Unlock()

    if !de.c.wuPathAllowed(udpAddr) {""", """de.lastSendAny = now
    if !de.c.wuPathAllowed(udpAddr) || now.After(de.trustBestAddrUntil) {
        if de.wuHoldHandshakeLocked(FLOW, buffs, offset) && !de.c.wuPathAllowed(udpAddr) {
            de.mu.Unlock()
            return nil
        }
    }
    de.mu.Unlock()
    return de.wuSendUDP(FLOW, udpAddr, buffs, offset)
}

func (de *endpoint) wuSendUDP(flow int, udpAddr epAddr, buffs [][]byte, offset int) error {
    if !de.c.wuPathAllowed(udpAddr) {""".replace("FLOW", flow))

    # Require both the ACL grant and an identity match on full and incremental maps.
    change(m, "if !nodeHasCap(filt, maybeCandidate, self, peercap.RelayTarget)",
           "if !wuPinnedRelay(maybeCandidate.StableID(), wuRelayDigest) || !nodeHasCap(filt, maybeCandidate, self, peercap.RelayTarget)")
    change(m, "if !nodeHasCap(c.filt, p, c.self, peercap.RelayTarget)",
           "if !wuPinnedRelay(p.StableID(), wuRelayDigest) || !nodeHasCap(c.filt, p, c.self, peercap.RelayTarget)")
    change(r, "type relayManager struct {", "type relayManager struct {\n\twuAllowed atomic.Pointer[key.NodePublic]")
    change(r, "func (r *relayManager) publishHasServersRunLoop() {", """func (r *relayManager) publishHasServersRunLoop() {
        var allowed *key.NodePublic
        if len(r.serversByNodeKey) == 1 {
            for k := range r.serversByNodeKey { allowed = &k }
        }
        r.wuAllowed.Store(allowed)""")
    change(r, "for _, v := range r.serversByNodeKey {\n\t\tbyDiscoKeys, ok :=", """for _, v := range r.serversByNodeKey {
        if !r.wuAllows(v.nodeKey) || v.nodeKey == wlb.ep.publicKey { continue }
        byDiscoKeys, ok :=""")
    # A peer offer does not identify the relay node. Re-request the pair's
    # allocation from the pinned server instead of trusting the offered address.
    change(r, "if newServerEndpoint.se.ServerDisco.IsZero() {", """if !newServerEndpoint.server.isValid() {
        wlb := newServerEndpoint.wlb
        if wlb.ep != nil && !wlb.lastBestIsTrusted && !r.hasActiveWorkForEndpointRunLoop(wlb.ep) {
            r.allocateAllServersRunLoop(wlb)
        }
        return
    }
    if !r.wuAllows(newServerEndpoint.server.nodeKey) { return }
    if newServerEndpoint.se.ServerDisco.IsZero() {""")
    change(r, "if !done.pongReceivedFrom.IsValid() {", "if !r.wuAllows(done.work.server.nodeKey) || !done.pongReceivedFrom.IsValid() {")
    change(r, "relayServerDisco: done.work.se.ServerDisco,", "relayServerDisco: done.work.se.ServerDisco,\n\t\twuRelay: done.work.server.nodeKey,")
    change(e, "type addrQuality struct {", "type addrQuality struct {\n\twuRelay key.NodePublic")
    change(e, "func (de *endpoint) setBestAddrLocked(v addrQuality) {", """func (de *endpoint) setBestAddrLocked(v addrQuality) {
        if v.vni.IsSet() {
            if v.epAddr == de.bestAddr.epAddr && v.wuRelay.IsZero() { v.wuRelay = de.bestAddr.wuRelay }
            if !de.c.relayManager.wuAllows(v.wuRelay) { return }
        }
        if de.bestAddr.vni.IsSet() && de.bestAddr.epAddr != v.epAddr {
            de.c.wuPaths.Delete(de.bestAddr.epAddr)
        }
        if v.vni.IsSet() { de.c.wuPaths.Store(v.epAddr, v.wuRelay) }""")
    change(e, "type endpoint struct {", "type endpoint struct {\n\twuPending *wuHandshake\n\twuLastRefresh mono.Time // protected by de.mu")
    change(e, "de.lastFullPing = 0", "de.lastFullPing = 0\n\tde.wuLastRefresh = 0")
    change(e, "de.sendDiscoPingsLocked(now, true)", "de.wuRecoverLocked(now)\n\t\tde.sendDiscoPingsLocked(now, true)", 2)
    files["wudesk_policy.go"] = (HERE / "policy.go").read_text().replace("@RELAY_SHA256@", digest)
    if multi:
        change("wudesk_policy.go", "len(b) == device.MessageResponseSize",
               "(len(b) == device.MessageResponseSize || len(b) == device.MessageHybridResponseSize)")
    replacements = {}
    for name, text in files.items():
        target = output / name
        target.write_text(text)
        replacements[str((original / name).resolve())] = str(target.resolve())
        replacements[str((original / name).absolute())] = str(target.resolve())
    subprocess.run(["gofmt", "-w", *sorted(set(replacements.values()))], check=True)
    return replacements


def relay_digest():
    # A personal pin belongs to the build owner, not in public source or logs.
    value = os.environ.get("WUDESK_RELAY_SHA256")
    if value is None:
        pin = Path.home() / ".config" / "WuDesk" / "peer-relay.sha256"
        value = pin.read_text().strip() if pin.is_file() else ""
    return value


def prepare_android(root):
    # gomobile launches its own Go build. Use the verified module selected by
    # the Android checkout, never edit the shared Go module cache.
    package = json.loads(subprocess.check_output(
        ["go", "mod", "download", "-json", "tailscale.com"], cwd=root, text=True))
    if not package["Version"].endswith("-6dce0b211825"):
        raise ValueError("Review the Android Tailscale revision before packaging")
    original = Path(package["Dir"])
    target = root / "wudesk-tailscale"
    if target.exists():
        raise FileExistsError(target)
    shutil.copytree(original, target, copy_function=shutil.copyfile)
    (target / "wgengine/magicsock").chmod(0o755)
    render(original, target, relay_digest())
    subprocess.run(["go", "mod", "edit", "-replace=tailscale.com=./wudesk-tailscale"],
                   cwd=root, check=True)


def test_transport(root):
    """Use the pinned module without editing its source or module cache."""
    with tempfile.TemporaryDirectory() as scratch:
        out = Path(scratch)
        files = render(root, out, relay_digest())
        virtual_test = root / "wgengine/magicsock/wudesk_policy_test.go"
        files[str(virtual_test)] = str(HERE / "policy_test.go")
        overlay = out / "policy.json"
        overlay.write_text(json.dumps({"Replace": files}))
        env = dict(os.environ, PWD=str(root))
        subprocess.run(["go", "test", "-count=1", "-timeout=100s", "-overlay=" + str(overlay),
                        "./wgengine/magicsock", "-run", "^(TestWuDesk.*|TestTwoDevicePing|TestDiscokeyChange|TestBetterAddr)$",
                        "-v"], cwd=root, env=env, check=True)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    command = parser.add_mutually_exclusive_group(required=True)
    command.add_argument("--android", type=Path)
    command.add_argument("--test", type=Path)
    args = parser.parse_args()
    if args.test:
        test_transport(args.test.resolve())
    else:
        prepare_android(args.android.resolve())
