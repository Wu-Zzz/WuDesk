package cn.crossdesk.mobile;

import java.nio.charset.StandardCharsets;
import org.junit.Test;
import static org.junit.Assert.*;

public class MeshStatusTest {
    private static final class Provider implements MeshStatus {
        String state = "Running";
        String route = "\"Relay\":\"hkg\"";
        int calls;

        public byte[] meshStatus() {
            String json = "{\"BackendState\":\"" + state + "\",\"Peer\":{\"key\":{" +
                    "\"TailscaleIPs\":[\"100.64.2.9\"],\"Active\":true," + route + "}}}";
            return json.getBytes(StandardCharsets.UTF_8);
        }

        public byte[] meshPing(String ip) {
            assertEquals("100.64.2.9", ip);
            calls++;
            return "{\"DERPRegionID\":20}".getBytes(StandardCharsets.UTF_8);
        }
    }

    @Test public void onlyProbeListedOverlayAddresses() {
        Provider provider = new Provider();
        for (String input : new String[]{"100.63.1.1:52888", "100.128.1.1:52888",
                "100.64.2.9.example:52888", "100.64.2.256:52888", "192.168.0.9:52888", "123456789"}) {
            assertEquals("", MeshStatus.overlayIp(input));
        }
        String ip = MeshStatus.overlayIp("100.64.2.9:52888");
        assertEquals("100.64.2.9", ip);
        assertEquals("", MeshStatus.checkPeer(provider, "100.64.2.10"));
        assertEquals(0, provider.calls);
        assertTrue(MeshStatus.checkPeer(provider, ip).contains("中继探测"));
        assertEquals(1, provider.calls);
        provider.state = "Stopped";
        assertTrue(MeshStatus.checkPeer(provider, ip).contains("已停止"));
        assertEquals(1, provider.calls);
    }

    @Test public void onlyNetworkErrorsAllowAutomaticIdRetry() {
        assertTrue(DirectFailure.offerId("timeout\nWD-IP-DIAL_TIMEOUT · TCP 52888"));
        assertTrue(DirectFailure.offerId("offline\nWD-IP-MESH_UNAVAILABLE · VPN"));
        for (String code : new String[]{"AUTH_RESPONSE", "MEDIA_SECURITY", "SESSION_PROTOCOL",
                "DIAL_FAILED_OTHER", "SESSION_ANSWER"})
            assertFalse(DirectFailure.offerId("failure\nWD-IP-" + code));
        assertFalse(DirectFailure.offerId(""));
        assertFalse(DirectFailure.offerId("cancelled"));
    }

    @Test public void homeRelayAndOutboundActivityDoNotConfirmAnyPath() {
        Provider provider = new Provider();
        assertEquals("", MeshStatus.lookup(provider, "100.64.2.9"));
        provider.route = "\"CurAddr\":null,\"PeerRelay\":\"peer\"";
        assertEquals(" · 节点中继", MeshStatus.lookup(provider, "100.64.2.9"));
        provider.route = "\"CurAddr\":\"192.168.1.2:41641\"";
        assertEquals(" · 直连", MeshStatus.lookup(provider, "100.64.2.9"));
    }
}
