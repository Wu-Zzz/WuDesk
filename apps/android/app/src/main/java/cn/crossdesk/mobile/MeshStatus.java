package cn.crossdesk.mobile;

import java.nio.charset.StandardCharsets;
import java.util.Iterator;
import org.json.JSONArray;
import org.json.JSONObject;

/** The combined application implements the local API. No peer data is persisted. */
public interface MeshStatus {
    byte[] meshStatus();

    static String lookup(MeshStatus provider, String ip) {
        return lookup(provider,ip,false);
    }
    static String lookup(MeshStatus provider, String ip, boolean relayOnly) {
        try {
            byte[] bytes = provider.meshStatus();
            if (bytes == null) return "";
            JSONObject snapshot = new JSONObject(new String(bytes, StandardCharsets.UTF_8));
            if (!"Running".equals(snapshot.optString("BackendState"))) return "";
            JSONObject peers = snapshot.getJSONObject("Peer");
            for (Iterator<String> it = peers.keys(); it.hasNext();) {
                JSONObject peer = peers.getJSONObject(it.next());
                if (!peer.optBoolean("Active")) continue;
                JSONArray addresses = peer.optJSONArray("TailscaleIPs");
                if (addresses == null) continue;
                for (int i = 0; i < addresses.length(); i++) {
                    if (!ip.equals(addresses.optString(i))) continue;
                    if (!peer.optString("CurAddr","").isEmpty()) return relayOnly ? "" : " · 直连";
                    if (!peer.optString("PeerRelay","").isEmpty()) return " · 节点中继";
                    String relay = peer.optString("Relay","");
                    if (!relay.isEmpty()) return " · 中继 " + relay;
                }
            }
        } catch (Exception unavailable) {
            // A failed status refresh does not imply either direct or relayed traffic.
        }
        return "";
    }
}
