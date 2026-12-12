"""Exercise the macOS supervisor in isolation. Never change the host VPN."""
import os
from pathlib import Path
import subprocess
import tempfile
import time

def wait_for(check):
    deadline = time.monotonic() + 5
    while not check():
        if time.monotonic() >= deadline:
            raise AssertionError("Timed out waiting for provider transition")
        time.sleep(.04)

def main():
    source = Path(__file__).resolve().parents[1] / "packaging/mac-network-service"
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        marker, states, starts = (base / name for name in ("active", "states", "starts"))
        def script(name, contents):
            path = base / name
            path.write_text("#!/bin/sh\n" + contents)
            path.chmod(0o755)
            return path
        probe = script("scutil", f'cat "{states}"')
        script("tailscale", "exit 0")
        script("tailscaled", f'echo $$ >> "{starts}"\nexec sleep 600')
        supervisor = script("supervisor", source.read_text().replace(
            "/Library/PrivilegedHelperTools/CrossDeskMesh", tmp).replace(
            "/usr/sbin/scutil", str(probe)).replace(
            "/var/run/local.crossdesk.mesh-system-vpn", str(marker)).replace("sleep 15", "sleep .1"))
        def state(value):
            staging = states.with_suffix(".new")
            staging.write_text(f'Available network connection services in the current set:\n'
                               f'* (Connected) other "Tailscale" [VPN:org.example.other]\n'
                               f'* ({value}) uuid "My VPN" [VPN:io.tailscale.ipn.macsys]\n')
            staging.replace(states)
        def pids():
            return starts.read_text().splitlines() if starts.exists() else []
        state("Connected")
        proc = subprocess.Popen([str(supervisor)], start_new_session=True)
        try:
            wait_for(marker.exists)
            assert not pids()
            state("Disconnected")
            wait_for(lambda: len(pids()) == 1 and not marker.exists())
            pid = int(pids()[0])
            state("Connecting")
            wait_for(marker.exists)
            try:
                os.kill(pid, 0)
            except ProcessLookupError:
                pass
            else:
                raise AssertionError("Bundled node did not stop")
            state("Disconnected")
            wait_for(lambda: len(pids()) == 2 and not marker.exists())
            print("PASS: active official VPN, inactive official VPN, other VPN, provider transitions")
        finally:
            proc.terminate()
            proc.wait(timeout=4)

if __name__ == "__main__":
    main()
