"""Sign the two verified WuDesk desktop installers on the release Mac."""
import argparse
import hashlib
import json
from pathlib import Path
import re

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

ROOT = Path(__file__).resolve().parent
KEY = Path.home() / "Library/Application Support/CrossDesk Mesh/Signing/wudesk-ota-ed25519.key"
PACKAGES = {"macos-arm64": "WuDesk-macOS-arm64.pkg", "windows-x64": "WuDesk-Windows-x64.exe"}


def sign_manifest(directory, manifest, key, public_key):
    if key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw).hex() != public_key:
        raise ValueError("Signing key does not match the public key embedded in WuDesk")
    version = manifest["version"]
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+-[0-9]+", version) or not manifest.get("releaseNotes", "").strip():
        raise ValueError("Expected WuDesk version and release notes")
    for platform, filename in PACKAGES.items():
        package = directory / filename
        if package.is_symlink() or not package.is_file() or not 0 < package.stat().st_size <= 2**31:
            raise ValueError(f"Invalid installer: {filename}")
        data = package.read_bytes()
        url = f"https://github.com/Wu-Zzz/WuDesk/releases/download/wudesk-v{version}/{filename}"
        record = dict(schema=1, platform=platform, version=version, filename=filename,
                      size=len(data), sha256=hashlib.sha256(data).hexdigest(), url=url)
        payload = json.dumps(record, separators=(",", ":"), sort_keys=True)
        signature = key.sign(payload.encode()).hex()
        manifest["downloads"][platform] = dict(record, update=dict(payload=payload, signature=signature))
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="Directory of verified release assets")
    directory = parser.parse_args().directory
    if KEY.is_symlink() or KEY.stat().st_mode & 0o077:
        raise PermissionError("Use an owner-only signing key")
    private = Ed25519PrivateKey.from_private_bytes(KEY.read_bytes())
    public = (ROOT / "packaging/update-public-key.hex").read_text(encoding="ascii").strip()
    manifest = sign_manifest(directory, json.loads((ROOT / "version.json").read_text(encoding="utf-8")),
                             private, public)
    android = directory / "WuDesk-Android-arm64.apk"
    if android.is_file():
        entry = manifest["downloads"]["android-arm64"]
        if entry["version"] != manifest["version"] or android.is_symlink():
            raise ValueError("Expected the verified APK for this release")
        entry.update(filename=android.name, size=android.stat().st_size,
                     sha256=hashlib.sha256(android.read_bytes()).hexdigest(),
                     url=f"https://github.com/Wu-Zzz/WuDesk/releases/download/wudesk-v{entry['version']}/{android.name}")
    output = directory / "mesh-version.json"
    temporary = output.with_suffix(".json.tmp")
    temporary.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    temporary.replace(output)


if __name__ == "__main__":
    main()
