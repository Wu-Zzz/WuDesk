"""Check the installed service's initial authorization response without signing in."""
import json
import plistlib
import selectors
import subprocess
import time
from pathlib import Path
from urllib.parse import urlsplit


def main():
    plist = Path("/Library/LaunchDaemons/local.crossdesk.mesh.plist")
    settings = plistlib.loads(plist.read_bytes())
    assert settings["EnvironmentVariables"]["TS_BIND_TO_INTERFACE_BY_ROUTE"] == "1"
    command = ["/Library/PrivilegedHelperTools/CrossDeskMesh/tailscale",
               "--socket=/var/run/crossdesk-mesh.sock"]
    state = json.loads(subprocess.check_output(command + ["status", "--json"], timeout=8))
    if state["BackendState"] != "NeedsLogin":
        raise RuntimeError("Use a fresh, signed-out test machine")
    with subprocess.Popen(command + ["up", "--json", "--timeout=45s"],
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as login:
        try:
            with selectors.DefaultSelector() as selector:
                selector.register(login.stdout, selectors.EVENT_READ)
                deadline = time.monotonic() + 40
                output = bytearray()
                while selector.select(max(0, deadline - time.monotonic())):
                    chunk = login.stdout.read1(16384)
                    if not chunk or len(output) + len(chunk) > 1048576:
                        break
                    output.extend(chunk)
                    try:
                        response, _ = json.JSONDecoder().raw_decode(output.decode().lstrip())
                    except (UnicodeDecodeError, json.JSONDecodeError):
                        continue
                    url = urlsplit(response.get("AuthURL", ""))
                    if url.scheme == "https" and url.netloc == "login.tailscale.com" and url.path:
                        print("Installed service returned a Tailscale HTTPS login URL.")
                        return
                    break
            raise RuntimeError("Authorization URL unavailable from installed service")
        finally:
            if login.poll() is None:
                login.terminate()


if __name__ == "__main__":
    main()
