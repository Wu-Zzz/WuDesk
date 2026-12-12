package cn.crossdesk.mobile;

import android.content.Context;
import androidx.test.platform.app.InstrumentationRegistry;
import org.junit.Test;
import static org.junit.Assert.*;

public class RememberDirectPasswordTest {
    @Test public void nativeIdIsBoundToAuthenticatedEndpointAndServer() throws Exception {
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        RecentConnections history = new RecentConnections(context);
        String server = "api.crossdesk.cn:9099", id = "100.100.10.19:52888";
        String pin = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        String changed = "1" + pin.substring(1);
        try {
            history.save(server, id, "peer", "windows", false, "", pin);
            assertEquals("", history.knownPublicId(server, id, pin));
            history.metadata(server, id, "peer", "windows", changed, "123456789");
            assertEquals("", history.knownPublicId(server, id, pin));
            history.metadata(server, id, "peer", "windows", pin, "123456789");
            assertEquals("123456789", history.knownPublicId(server, id, pin));
            assertEquals("", history.password(server, id));
            assertEquals("", history.knownPublicId(server, id, changed));
            assertEquals("", history.knownPublicId("another.invalid:9099", id, pin));
            history.save(server, id, "peer", "windows", false, "", changed);
            assertEquals("", history.knownPublicId(server, id, changed));
        } finally {
            history.delete(server, id);
        }
    }

    @Test public void reuseOnlyForTheSameEndpointWithAnExplicitOptIn() throws Exception {
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        String server = "remember-test.invalid:9099";
        String id = NativeSession.directEndpoint("100.75.10.13");
        String explicit = NativeSession.directEndpoint("100.75.10.13:52888");
        assertEquals(explicit, id);
        RecentConnections history = new RecentConnections(context);
        String scope = "remote-password:" + server + ":" + id;
        try {
            String pin = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
            // Simulate the endpoint-only record and encrypted secret used before pinning.
            org.json.JSONObject legacy = new org.json.JSONObject().put("id", id).put("remember", true);
            context.getSharedPreferences("settings", Context.MODE_PRIVATE).edit()
                    .putString("recentList:" + server, new org.json.JSONArray().put(legacy).toString()).commit();
            new SecretStore(context).put(scope, "A1b2C3");
            assertTrue(history.remembersPassword(server, id));
            assertEquals("", history.password(server, id));
            assertEquals("", history.knownMeshEndpoint(server, "100.75.10.13"));
            history.save(server, id, "test", "windows", true, "A1b2C3", pin);
            assertEquals(id, history.knownMeshEndpoint(server, "100.75.10.13"));
            RecentConnections reopened = new RecentConnections(context);
            assertTrue(reopened.remembersPassword(server, explicit));
            assertEquals("A1b2C3", reopened.password(server, explicit));
            assertEquals("", reopened.password(server, "100.75.10.13:52889"));
            assertEquals("", reopened.password("other.invalid:9099", explicit));
            reopened.save(server, explicit, "test", "windows", false, "");
            assertEquals("", new SecretStore(context).get(scope));
            // Simulate a stale encrypted record surviving an interrupted removal.
            new SecretStore(context).put(scope, "A1b2C3");
            assertEquals("", history.password(server, id));
        } finally {
            history.delete(server, id);
        }
    }
}
