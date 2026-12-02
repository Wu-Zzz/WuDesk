"""Build the integrated client using this fork and a disposable Tailscale checkout."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

ANDROID = "http://schemas.android.com/apk/res/android"
ATTR = "{" + ANDROID + "}"
ET.register_namespace("android", ANDROID)


def replace(path, before, after):
    source = path.read_text()
    if source.count(before) != 1:
        raise ValueError(f"Unexpected upstream source in {path}: {before}")
    path.write_text(source.replace(before, after))


def integrate(ts, crossdesk, apk):
    release = json.loads(Path(__file__).with_name("native-release.json").read_text())
    if hashlib.sha256(apk.read_bytes()).hexdigest() != release["sha256"]:
        raise ValueError("CrossDesk APK digest mismatch")
    with ZipFile(apk) as bundle:
        # Some releases reuse a mobile APK from an earlier desktop-only commit.
        revision = json.loads(bundle.read("assets/SourceMetadata.json"))["revision"]
        if not re.fullmatch("[0-9a-f]{40}", revision):
            raise ValueError("Invalid source commit in the official APK metadata")
        native_inputs = [
            "apps/android/native", "apps/android/app/build.gradle",
            "apps/android/app/src/main/java/cn/crossdesk/mobile/NativeSession.java",
            "apps/android/scripts/build_native.py", "deps/submodules/minirtc",
            "libs/controller", "libs/wire",
        ]
        changed = subprocess.check_output(
            ["git", "diff", "--name-only", "--ignore-submodules=dirty", revision, "--", *native_inputs],
            cwd=crossdesk, text=True,
        )
        if changed:
            raise ValueError(
                f"The official APK was built at {revision}. Update mesh/android/native-release.json "
                f"to a matching ARM64 release before packaging these changed native inputs:\n{changed}"
            )
        root = ts / "android"
        lib = root / "crossdesk"
        src = lib / "src/main"
        shutil.copytree(crossdesk / "apps/android/app/src/main", src)
        shutil.copyfile(Path(__file__).with_name("library.gradle.kts"), lib / "build.gradle.kts")
        native = [n for n in bundle.namelist() if n.startswith("lib/arm64-v8a/") and n.endswith(".so")]
        if not native:
            raise ValueError("Missing CrossDesk ARM64 native code")
        for item in native:
            target = src / "jniLibs/arm64-v8a" / Path(item).name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(bundle.read(item))
        for item in bundle.namelist():
            if item.startswith("assets/") and not item.endswith("/") and ".." not in Path(item).parts:
                target = src / item
                if not target.exists():
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(bundle.read(item))

    manifest = src / "AndroidManifest.xml"
    tree = ET.parse(manifest)
    app = tree.find("application")
    app.attrib.clear()
    for component in app:
        name = component.get(ATTR + "name")
        if name and name.startswith("."):
            component.set(ATTR + "name", "cn.crossdesk.mobile" + name)
    activity = app.find("activity")
    activity.set(ATTR + "exported", "false")
    activity.set(ATTR + "theme", "@style/AppTheme")
    activity.remove(activity.find("intent-filter"))
    tree.write(manifest, encoding="utf-8", xml_declaration=True)

    lib_versions = root / "gradle/libs.versions.toml"
    replace(lib_versions, "[plugins]", '[plugins]\nandroid-library = { id = "com.android.library", version.ref = "agp" }')
    with (root / "settings.gradle.kts").open("a") as settings:
        settings.write('\ninclude(":crossdesk")\n')
    gradle = root / "build.gradle.kts"
    replace(gradle, "  alias(libs.plugins.android.application)", "  alias(libs.plugins.android.application)\n  alias(libs.plugins.android.library) apply false")
    replace(gradle, "    minSdk = 26", '    applicationId = "io.github.wuzzz.crossdeskmesh"\n    ndk { abiFilters += "arm64-v8a" }\n    minSdk = 26')
    replace(gradle, "  // Android dependencies.", '  implementation(project(":crossdesk"))\n  // Android dependencies.')
    manifest = root / "src/main/AndroidManifest.xml"
    manifest.write_text(manifest.read_text().replace('android:label="Tailscale"', 'android:label="CrossDesk Mesh"').replace('android:label="@string/app_name"', 'android:label="CrossDesk Mesh"'))

    shortcuts = root / "src/main/res/xml/shortcuts.xml"
    shortcuts.write_text(shortcuts.read_text().replace('android:targetPackage="com.tailscale.ipn"', 'android:targetPackage="io.github.wuzzz.crossdeskmesh"'))

    screen = root / "src/main/java/com/tailscale/ipn/ui/view/PeerDetails.kt"
    replace(screen, '  ) { innerPadding ->\n    LazyColumn(', '''  ) { innerPadding ->
    val context = androidx.compose.ui.platform.LocalContext.current
    val meshIP = state.node.displayAddresses.firstOrNull {
      it.type == com.tailscale.ipn.ui.util.DisplayAddress.addrType.V4
    }?.address
    LazyColumn(''')
    replace(screen, '      item(key = "tailscaleAddresses") {', '''      if (meshIP != null) {
        item(key = "remoteDesktop") {
          androidx.compose.material3.Button(
              onClick = {
                val intent = android.content.Intent(context, cn.crossdesk.mobile.MainActivity::class.java)
                intent.putExtra("mesh_peer", "$meshIP:52888")
                context.startActivity(intent)
              },
              modifier = Modifier.padding(16.dp),
          ) { Text("远程桌面") }
        }
      }
      item(key = "tailscaleAddresses") {''')
if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    for arg in ("tailscale", "crossdesk", "apk"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    integrate(args.tailscale, args.crossdesk, args.apk)
