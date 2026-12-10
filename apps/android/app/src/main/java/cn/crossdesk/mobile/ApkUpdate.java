package cn.crossdesk.mobile;

import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import org.json.JSONObject;
import javax.net.ssl.HttpsURLConnection;
import java.io.*;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.Locale;
import java.util.function.IntConsumer;

/** Only the installed WuDesk signer can authorize a replacement. The manifest
 * selects a version and checksum, never an arbitrary URL, package or installer. */
final class ApkUpdate {
    static final String PACKAGE = "io.github.wuzzz.crossdeskmesh";
    static final String RELEASES = "https://github.com/Wu-Zzz/WuDesk/releases/";
    static final String NAME = "WuDesk-Android-arm64.apk";
    static final int PERMISSION_REQUEST = 4941;
    final String version, url, sha256;
    final long size, code;

    private ApkUpdate(String version, JSONObject entry, long code) throws Exception {
        this.version = version;
        this.code = code;
        url = RELEASES + "download/wudesk-v" + version + "/" + NAME;
        size = entry.getLong("size");
        sha256 = entry.getString("sha256");
        if (!version.matches("[0-9]+\\.[0-9]+\\.[0-9]+-[0-9]+") ||
                !version.equals(entry.getString("version")) || !url.equals(entry.getString("url")) ||
                !NAME.equals(entry.getString("filename")) || !sha256.matches("[0-9a-f]{64}") ||
                code <= 0 || size <= 0 || size > 256L*1024*1024) throw new IOException("Invalid APK metadata");
    }

    static ApkUpdate parse(byte[] bytes, String version) {
        try {
            JSONObject root = new JSONObject(new String(bytes, StandardCharsets.UTF_8));
            return new ApkUpdate(version, root.getJSONObject("downloads").getJSONObject("android-arm64"),
                    root.getLong("androidVersionCode"));
        } catch (Exception ignored) { return null; } // Legacy manifest: keep the release-page link.
    }

    private HttpsURLConnection connect() throws IOException {
        URL next = new URL(url);
        for (int i = 0; i < 6; i++) {
            String host = next.getHost();
            if (!"https".equals(next.getProtocol()) || next.getUserInfo() != null ||
                    (next.getPort() != -1 && next.getPort() != 443) ||
                    !(host.equals("github.com") || host.equals("release-assets.githubusercontent.com") ||
                      host.equals("objects.githubusercontent.com"))) throw new IOException("Unexpected APK host");
            HttpsURLConnection conn = (HttpsURLConnection)next.openConnection();
            conn.setConnectTimeout(12000);
            conn.setReadTimeout(30000);
            conn.setInstanceFollowRedirects(false);
            conn.setRequestProperty("Accept-Encoding", "identity");
            try {
                int status = conn.getResponseCode();
                if (status == 200 && (conn.getContentLengthLong() == -1 || conn.getContentLengthLong() == size))
                    return conn;
                String target = conn.getHeaderField("Location");
                if (status < 300 || status >= 400 || target == null) throw new IOException("APK unavailable");
                next = new URL(next, target);
            } catch (IOException e) { conn.disconnect(); throw e; }
            conn.disconnect();
        }
        throw new IOException("Too many redirects");
    }

    @SuppressWarnings("deprecation")
    private static Signature signer(PackageInfo info) throws IOException {
        Signature[] signers = Build.VERSION.SDK_INT >= 28
                ? (info.signingInfo == null ? null : info.signingInfo.getApkContentsSigners()) : info.signatures;
        if (signers == null || signers.length != 1) throw new IOException("Missing or ambiguous APK signer");
        return signers[0];
    }

    @SuppressWarnings("deprecation")
    private static long versionCode(PackageInfo info) {
        return Build.VERSION.SDK_INT >= 28 ? info.getLongVersionCode() : info.versionCode;
    }

    @SuppressWarnings("deprecation")
    void verify(PackageManager pm, File file) throws Exception {
        if (file.length() != size) throw new IOException("Wrong APK size");
        MessageDigest digest = MessageDigest.getInstance("SHA-256");
        try (InputStream input = new FileInputStream(file)) {
            byte[] buf = new byte[65536];
            for (int n; (n = input.read(buf)) != -1;) digest.update(buf, 0, n);
        }
        StringBuilder hex = new StringBuilder();
        for (byte b : digest.digest()) hex.append(String.format(Locale.ROOT, "%02x", b & 255));
        if (!sha256.contentEquals(hex)) throw new IOException("Wrong APK checksum");
        int flags = Build.VERSION.SDK_INT >= 28 ? PackageManager.GET_SIGNING_CERTIFICATES : PackageManager.GET_SIGNATURES;
        PackageInfo installed = pm.getPackageInfo(PACKAGE, flags);
        PackageInfo incoming = pm.getPackageArchiveInfo(file.getPath(), flags);
        if (incoming == null || !PACKAGE.equals(incoming.packageName) || !version.equals(incoming.versionName) ||
                versionCode(incoming) != code || code <= versionCode(installed) ||
                !signer(installed).equals(signer(incoming))) throw new IOException("APK identity mismatch");
    }

    File download(android.content.Context context, IntConsumer progress) throws Exception {
        File dir = new File(context.getCacheDir(), "updates");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("No cache directory");
        File apk = new File(dir, sha256 + ".apk");
        File[] stale = dir.listFiles();
        if (stale != null) for (File other : stale) {
            if (!other.equals(apk) && other.getName().endsWith(".apk") &&
                    other.lastModified() < System.currentTimeMillis() - 86400000L) other.delete();
        }
        if (apk.exists()) {
            try { verify(context.getPackageManager(), apk); return apk; }
            catch (Exception invalid) { if (!apk.delete()) throw invalid; }
        }
        File part = File.createTempFile("update-", ".apk", dir);
        try {
            HttpsURLConnection conn = connect();
            try (InputStream in = conn.getInputStream(); OutputStream out = new FileOutputStream(part)) {
                byte[] bytes = new byte[65536];
                long count = 0;
                int last = -1;
                for (int n; (n = in.read(bytes)) != -1;) {
                    count += n;
                    if (count > size || Thread.currentThread().isInterrupted()) throw new IOException("Transfer stopped");
                    out.write(bytes, 0, n);
                    int percent = (int)(100 * count / size);
                    if (percent != last) { last = percent; progress.accept(percent); }
                }
            } finally { conn.disconnect(); }
            verify(context.getPackageManager(), part);
            if (!part.renameTo(apk)) throw new IOException("Could not stage APK");
            return apk;
        } finally { if (part.exists()) part.delete(); }
    }

    static void install(MainActivity activity, File apk) {
        if (!activity.getPackageManager().canRequestPackageInstalls()) {
            activity.startActivityForResult(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + PACKAGE)), PERMISSION_REQUEST);
            return;
        }
        Uri uri = new Uri.Builder().scheme("content").authority(PACKAGE + ".updates")
                .appendPath("apk").appendPath(apk.getName()).build();
        activity.startActivity(new Intent(Intent.ACTION_VIEW)
                .setDataAndType(uri, "application/vnd.android.package-archive")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
    }
}
