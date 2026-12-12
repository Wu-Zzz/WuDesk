"""Build the integrated client using this fork and a disposable Tailscale checkout."""
import argparse
import json
import shutil
import subprocess
import sys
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
    release = json.loads(Path(__file__).resolve().parents[1].joinpath("version.json").read_text())
    version = release["downloads"]["android-arm64"]["version"]
    with ZipFile(apk) as bundle:
        revision = json.loads(bundle.read("assets/SourceMetadata.json"))["revision"]
        head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=crossdesk, text=True).strip()
        if revision != head:
            raise ValueError("CrossDesk native APK must be built from the same commit as the Java client")
        root = ts / "android"
        lib = root / "crossdesk"
        src = lib / "src/main"
        shutil.copytree(crossdesk / "apps/android/app/src/main", src)
        shutil.copyfile(Path(__file__).with_name("library.gradle.kts"), lib / "build.gradle.kts")
        replace(lib / "build.gradle.kts", "@WUDESK_VERSION@", version)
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

    # The native app generates its cursor resources during Gradle preBuild.
    # The integrated client uses a library module with its own build file.
    subprocess.run([sys.executable, crossdesk / "scripts/generate_mobile_cursors.py",
                    "android", src / "res"], check=True)
    shutil.copyfile(ts / "LICENSE", src / "assets/Tailscale-Android-LICENSE.txt")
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
    activity.set(ATTR + "enableOnBackInvokedCallback", "false")
    activity.remove(activity.find("intent-filter"))
    shutil.copyfile(Path(__file__).with_name("WuDeskLauncher.java"),
                    src / "java/cn/crossdesk/mobile/WuDeskLauncher.java")
    tree.write(manifest, encoding="utf-8", xml_declaration=True)

    # Hosted builds can hit Maven Central rate limits on shared runner IPs.
    for build_file in [root / "settings.gradle.kts", root / "build.gradle.kts", lib / "build.gradle.kts"]:
        replace(build_file, "mavenCentral()", 'maven("https://maven-central.storage-download.googleapis.com/maven2/"); mavenCentral()')

    lib_versions = root / "gradle/libs.versions.toml"
    replace(lib_versions, "[plugins]", '[plugins]\nandroid-library = { id = "com.android.library", version.ref = "agp" }')
    with (root / "settings.gradle.kts").open("a") as settings:
        settings.write('\ninclude(":crossdesk")\n')
    gradle = root / "build.gradle.kts"
    replace(gradle, "  alias(libs.plugins.android.application)", "  alias(libs.plugins.android.application)\n  alias(libs.plugins.android.library) apply false")
    replace(gradle, "    minSdk = 26", '    applicationId = "io.github.wuzzz.crossdeskmesh"\n    ndk { abiFilters += "arm64-v8a" }\n    minSdk = 26')
    replace(gradle, "versionCode = computeVersionCode()", f'versionCode = {int(release["androidVersionCode"])}')
    with (root / "proguard-rules.pro").open("a") as rules:
        # CrossDesk JNI looks up Java methods and classes by their original names.
        rules.write("\n-keep class cn.crossdesk.mobile.** { *; }\n")
    replace(gradle, 'versionName = getVersionProperty("VERSION_LONG")', f'versionName = "{version}"')
    replace(gradle, "  // Android dependencies.", '  implementation(project(":crossdesk"))\n  // Android dependencies.')
    manifest = root / "src/main/AndroidManifest.xml"
    # Keep the VPN application, deep links and quick settings. Move the single
    # launcher filter and shortcuts to a clean, remote-desktop-only entry point.
    ET.register_namespace("tools", "http://schemas.android.com/tools")
    tree = ET.parse(manifest)
    app = tree.find("application")
    app.set(ATTR + "label", "WuDesk")
    tree.getroot().insert(0, ET.Element("uses-permission", {
        ATTR + "name": "android.permission.REQUEST_INSTALL_PACKAGES",
    }))
    (root / "src/main/java/com/tailscale/ipn/WuDeskUpdateProvider.kt").write_text(
        "package com.tailscale.ipn\nclass WuDeskUpdateProvider : androidx.core.content.FileProvider()\n")
    provider = ET.SubElement(app, "provider", {
        ATTR + "name": "com.tailscale.ipn.WuDeskUpdateProvider",
        ATTR + "authorities": "io.github.wuzzz.crossdeskmesh.updates",
        ATTR + "exported": "false",
        ATTR + "grantUriPermissions": "true",
    })
    ET.SubElement(provider, "meta-data", {
        ATTR + "name": "android.support.FILE_PROVIDER_PATHS",
        ATTR + "resource": "@xml/wudesk_update_paths",
    })
    (root / "src/main/res/xml/wudesk_update_paths.xml").write_text(
        '<paths><cache-path name="apk" path="updates/" /></paths>')
    for icon in ("icon", "roundIcon"):
        app.set(ATTR + icon, "@mipmap/wudesk_launcher")
    shutil.copyfile(src / "res/mipmap-anydpi-v26/ic_launcher.xml",
                    src / "res/mipmap-anydpi-v26/wudesk_launcher.xml")
    vpn = app.find("activity[@android:name='MainActivity']", {"android": ANDROID})
    vpn.set(ATTR + "launchMode", "singleTop")
    launcher = ET.SubElement(app, "activity", {
        ATTR + "name": "cn.crossdesk.mobile.WuDeskLauncher",
        ATTR + "exported": "true",
        ATTR + "theme": "@android:style/Theme.NoDisplay",
    })
    for element in (vpn.find("intent-filter[action][category]"), vpn.find("meta-data")):
        vpn.remove(element)
        launcher.append(element)
    assert launcher.find("intent-filter/action").get(ATTR + "name") == "android.intent.action.MAIN"
    assert launcher.find("meta-data").get(ATTR + "name") == "android.app.shortcuts"
    tree.write(manifest, encoding="utf-8", xml_declaration=True)

    shortcuts = root / "src/main/res/xml/shortcuts.xml"
    shortcuts.write_text(shortcuts.read_text().replace('android:targetPackage="com.tailscale.ipn"', 'android:targetPackage="io.github.wuzzz.crossdeskmesh"'))

    settings = root / "src/main/java/com/tailscale/ipn/ui/view/SettingsView.kt"
    replace(settings, '      ListItemText(R.string.bug_report, onClick = nav.onNavigateToBugReport)\n\n      Lists.ItemDivider()\n', '')
    replace(settings, '          R.string.about_tailscale,', '          title = "WuDesk",')

    # Notifications are optional. On Android 13+, a denied permission can
    # remain denied with no system prompt. Never gate the Running peer list
    # on this application-level rationale. Leave VPN consent and Settings alone.
    permissions = root / "src/main/java/com/tailscale/ipn/ui/model/Permissions.kt"
    replace(permissions, "return all.mapNotNull { permission ->",
            "return all.filterNot { it.name == Manifest.permission.POST_NOTIFICATIONS }.mapNotNull { permission ->")

    views = root / "src/main/java/com/tailscale/ipn/ui/view"
    shutil.copyfile(Path(__file__).with_name("WuDeskLogin.kt"), views / "WuDeskLogin.kt")
    main = views / "MainView.kt"
    replace(main, '  val currentPingDevice by viewModel.pingViewModel.peer.collectAsState()',
            '  val login = rememberWuDeskLogin()\n  val currentPingDevice by viewModel.pingViewModel.peer.collectAsState()')
    replace(main, '                { viewModel.login() },', '                { login.start(viewModel) },')
    replace(main, '                { viewModel.showVPNPermissionLauncherIfUnauthorized() },',
            '                { viewModel.showVPNPermissionLauncherIfUnauthorized() },\n                { WuDeskLoginHelp(login) },')
    replace(main, '    showVPNPermissionLauncher: () -> Unit,',
            '    showVPNPermissionLauncher: () -> Unit,\n    loginHelp: @Composable () -> Unit = {},')
    replace(main, '          PrimaryActionButton(onClick = loginAction) {',
            '          loginHelp()\n          PrimaryActionButton(onClick = loginAction) {')

    # A peer can still be reachable while the coordination server reports it offline.
    shutil.copyfile(Path(__file__).with_name("WuDeskPresence.kt"), views / "WuDeskPresence.kt")
    status = views.parent / "model/IpnState.kt"
    replace(status, '      val LastSeen: String? = null,',
            '      val LastSeen: String? = null,\n      val LastHandshake: String? = null,')
    application = views.parent.parent / "App.kt"
    replace(application, "libtailscale.AppContext, ViewModelStoreOwner {",
            "libtailscale.AppContext, ViewModelStoreOwner, cn.crossdesk.mobile.MeshStatus {")
    replace(application, "  fun getLibtailscaleApp(): libtailscale.Application {",
            """  override fun meshStatus(): ByteArray? =
      getLibtailscaleApp().callLocalAPI(2000L, "GET", "/localapi/v0/status", null).bodyBytes()

  override fun meshPing(ip: String): ByteArray? =
      getLibtailscaleApp().callLocalAPI(
          2500L, "POST", "/localapi/v0/ping?ip=${android.net.Uri.encode(ip)}&type=disco", null).bodyBytes()

  fun getLibtailscaleApp(): libtailscale.Application {""")
    activity = views.parent.parent / "MainActivity.kt"
    replace(activity, '      AppTheme {\n        Surface(color =',
            '      AppTheme {\n        com.tailscale.ipn.ui.view.WuDeskPresence {\n        Surface(color =')
    replace(activity, '        // Login actions are app wide.',
            '        }\n        // Login actions are app wide.')
    for view in ("MainView.kt", "SearchView.kt"):
        replace(views / view, 'peer.connectedColor(netmap)', 'peerColor(peer, netmap)')
    replace(views / "PeerDetails.kt", 'state.node.connectedColor(state.netmap)',
            'peerColor(state.node, state.netmap)')
    replace(views / "PeerDetails.kt", 'stringResource(id = state.node.connectedStrRes(state.netmap))',
            'peerStatus(state.node, state.netmap)')

    # Keep row navigation and long-press actions. The same shortcut is also
    # available in search results and on the original details screen.
    replace(main, "          ListItem(\n              modifier =\n                  Modifier.combinedClickable(",
            "          ListItem(\n              trailingContent = { WuDeskConnect(peer) },\n"
            "              modifier =\n                  Modifier.combinedClickable(")
    replace(views / "SearchView.kt", '                item(key = "peer_${peer.StableID}") {\n                  ListItem(',
            '                item(key = "peer_${peer.StableID}") {\n                  ListItem(\n'
            '                      trailingContent = { WuDeskConnect(peer) },')
    replace(views / "PeerDetails.kt", '      item(key = "tailscaleAddresses") {',
            '      item(key = "remoteDesktop") { WuDeskConnect(state.node) }\n'
            '      item(key = "tailscaleAddresses") {')


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    for arg in ("tailscale", "crossdesk", "apk"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    integrate(args.tailscale, args.crossdesk, args.apk)
