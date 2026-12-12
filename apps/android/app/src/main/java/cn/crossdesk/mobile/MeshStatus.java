package cn.crossdesk.mobile;

import java.nio.charset.StandardCharsets;
import java.util.Iterator;
import org.json.JSONArray;
import org.json.JSONObject;

/** The combined application implements the local API. No peer data is persisted. */
public interface MeshStatus {
    byte[] meshStatus();
    byte[] meshPing(String ip);

    // directEndpoint normalizes numeric addresses. Do not treat a domain with a
    // numeric prefix as a peer, or put unchecked address text into the LocalAPI URL.
    static String overlayIp(String target) {
        int colon = target.indexOf(':');
        if (colon < 0) return "";
        String ip = target.substring(0, colon);
        if (!ip.matches("100[.](6[4-9]|[7-9][0-9]|1[01][0-9]|12[0-7])[.]([0-9]{1,3})[.]([0-9]{1,3})")) return "";
        String[] parts = ip.split("[.]");
        for (int i = 2; i < 4; i++) {
            if ((parts[i].length() > 1 && parts[i].startsWith("0")) || Integer.parseInt(parts[i]) > 255) return "";
        }
        return ip;
    }

    static String checkPeer(MeshStatus provider, String ip) {
        try {
            JSONObject snapshot = new JSONObject(new String(provider.meshStatus(), StandardCharsets.UTF_8));
            switch (snapshot.optString("BackendState")) {
                case "NeedsLogin": return "内置 Tailscale 需要登录。";
                case "Stopped": return "内置 Tailscale 已停止。";
                case "NeedsMachineAuth": return "请在 Tailscale 管理台批准本机。";
                case "Running": break;
                default: return "";
            }
            if (findPeer(snapshot, ip) == null) return "";
            JSONObject reply = new JSONObject(new String(provider.meshPing(ip), StandardCharsets.UTF_8));
            if (!reply.optString("Err", "").isEmpty()) return "";
            if (!reply.isNull("Endpoint") && !reply.optString("Endpoint").isEmpty())
                return "Tailscale 探测收到直连回应，请核对电脑显示的 IP 直连端口。";
            if (!reply.isNull("PeerRelay") && !reply.optString("PeerRelay").isEmpty())
                return "Tailscale 节点中继有回应，请核对电脑显示的 IP 直连端口。";
            if (reply.optInt("DERPRegionID") > 0) return "Tailscale 收到中继探测回应，尚未确认直连。";
        } catch (Exception unavailable) {
            // The desktop dial is independent and may still succeed.
        }
        return "";
    }

    private static JSONObject findPeer(JSONObject snapshot, String ip) {
        JSONObject peers = snapshot.optJSONObject("Peer");
        if (peers == null) return null;
        for (Iterator<String> it = peers.keys(); it.hasNext();) {
            JSONObject peer = peers.optJSONObject(it.next());
            if (peer == null) continue;
            JSONArray addresses = peer.optJSONArray("TailscaleIPs");
            if (addresses == null) continue;
            for (int i = 0; i < addresses.length(); i++)
                if (ip.equals(addresses.optString(i))) return peer;
        }
        return null;
    }

    static String lookup(MeshStatus provider, String ip) {
        try {
            byte[] bytes = provider.meshStatus();
            if (bytes == null) return "";
            JSONObject snapshot = new JSONObject(new String(bytes, StandardCharsets.UTF_8));
            if (!"Running".equals(snapshot.optString("BackendState"))) return "";
            JSONObject peer = findPeer(snapshot, ip);
            if (peer == null || !peer.optBoolean("Active")) return "";
            if (!peer.isNull("CurAddr") && !peer.optString("CurAddr").isEmpty()) return " · 直连";
            if (!peer.isNull("PeerRelay") && !peer.optString("PeerRelay").isEmpty()) return " · 节点中继";
            // Relay is the home region, even when every packet timed out.
        } catch (Exception unavailable) {
            // A failed status refresh does not imply either direct or relayed traffic.
        }
        return "";
    }
}
