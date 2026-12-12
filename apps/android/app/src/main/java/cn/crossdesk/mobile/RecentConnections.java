package cn.crossdesk.mobile;

import android.content.Context;
import android.content.SharedPreferences;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.Locale;
import java.util.Set;
import java.util.TreeSet;

/** History and encrypted passwords are isolated by server; history never contains secrets. */
final class RecentConnections {
    private final SharedPreferences preferences;
    private final SecretStore secrets;
    private final Context context;
    RecentConnections(Context context){this.context=context.getApplicationContext();preferences=context.getSharedPreferences("settings",Context.MODE_PRIVATE);secrets=new SecretStore(context);}
    private String key(String server){return "recentList:"+server;}
    private String credential(String server,String id){return "remote-password:"+server+":"+id;}
    static String storageKey(String server, String id) {
        byte[] scope = new JSONArray().put(server).put(id).toString().getBytes(StandardCharsets.UTF_8);
        try {
            byte[] hash = MessageDigest.getInstance("SHA-256").digest(scope);
            StringBuilder key = new StringBuilder(64);
            for (byte b : hash) key.append(String.format(Locale.ROOT, "%02x", b & 255));
            return key.toString();
        } catch (java.security.NoSuchAlgorithmException error) {
            throw new IllegalStateException(error);
        }
    }
    SharedPreferences deviceProfile(String server, String id) {
        String key = storageKey(server.toLowerCase(Locale.ROOT), id);
        return context.getSharedPreferences("session-profile-" + key, Context.MODE_PRIVATE);
    }
    JSONArray list(String server){
        try {
            if(!preferences.contains(key(server))){
                String legacy=preferences.getString("recent:"+server,"");
                if(!legacy.isEmpty())return new JSONArray().put(new JSONObject().put("id",legacy).put("name",legacy));
            }
            return new JSONArray(preferences.getString(key(server),"[]"));
        }
        catch(org.json.JSONException error){return new JSONArray();}
    }
    String knownMeshEndpoint(String server, String ip) {
        JSONArray records = list(server);
        for (int i = 0; i < records.length(); i++) {
            JSONObject record = records.optJSONObject(i);
            if (record == null) continue;
            String endpoint = record.optString("id");
            if (endpoint.startsWith(ip + ":") && record.optString("spki").matches("[0-9a-f]{64}"))
                return endpoint;
        }
        return "";
    }
    // Only try a LAN address the user has already authenticated, on a
    // directly connected Wi-Fi/Ethernet subnet, using its own stored secret.
    @SuppressWarnings("deprecation")
    String localEndpoint(String server, String target, String pin) {
        if (MeshStatus.overlayIp(target).isEmpty() || !pin.matches("[0-9a-f]{64}")) return "";
        JSONArray records = list(server);
        try {
            android.net.ConnectivityManager cm = context.getSystemService(android.net.ConnectivityManager.class);
            for (android.net.Network network : cm.getAllNetworks()) {
                android.net.NetworkCapabilities caps = cm.getNetworkCapabilities(network);
                if (caps == null || !caps.hasCapability(android.net.NetworkCapabilities.NET_CAPABILITY_NOT_VPN) ||
                        !(caps.hasTransport(android.net.NetworkCapabilities.TRANSPORT_WIFI) ||
                          caps.hasTransport(android.net.NetworkCapabilities.TRANSPORT_ETHERNET))) continue;
                android.net.LinkProperties links = cm.getLinkProperties(network);
                if (links == null) continue;
                for (int i = 0; i < records.length(); i++) {
                    JSONObject item = records.optJSONObject(i);
                    if (item == null || !item.optBoolean("remember") || !pin.equals(item.optString("spki"))) continue;
                    String endpoint = item.optString("id");
                    int colon = endpoint.indexOf(':');
                    if (colon < 0 || !endpoint.substring(0, colon).matches("[0-9]{1,3}([.][0-9]{1,3}){3}")) continue;
                    java.net.InetAddress dest = java.net.InetAddress.getByName(endpoint.substring(0, colon));
                    if (!dest.isSiteLocalAddress()) continue;
                    for (android.net.LinkAddress source : links.getLinkAddresses()) {
                        if (!(source.getAddress() instanceof java.net.Inet4Address) ||
                                source.getAddress().equals(dest) || source.getPrefixLength() < 1) continue;
                        int difference = java.nio.ByteBuffer.wrap(source.getAddress().getAddress()).getInt()
                                ^ java.nio.ByteBuffer.wrap(dest.getAddress()).getInt();
                        if ((difference >>> (32 - source.getPrefixLength())) == 0) return endpoint;
                    }
                }
            }
        } catch (Exception unavailable) { /* Keep the requested Tailscale address. */ }
        return "";
    }
    String knownPublicId(String server, String endpoint, String pin) {
        if (!"api.crossdesk.cn:9099".equalsIgnoreCase(server) ||
                MeshStatus.overlayIp(endpoint).isEmpty() || !pin.matches("[0-9a-f]{64}")) return "";
        JSONObject item = find(list(server), endpoint);
        if (item == null || !pin.equals(item.optString("spki"))) return "";
        String id = item.optString("wudesk_public_id");
        return id.matches("[0-9]{9}") ? id : "";
    }
    boolean remembersPassword(String server,String id){
        JSONObject item = find(list(server), id);
        return item != null && item.optBoolean("remember");
    }
    String fingerprint(String server,String id) {
        JSONObject item=find(list(server),id);
        String key=item==null?"":item.optString("spki");
        return key.matches("[0-9a-f]{64}")?key:"";
    }
    private String boundCredential(String server,String id,String ref) {
        return credential(server,id)+":domain-v1:"+ref;
    }
    String password(String server,String id)throws Exception {
        JSONObject item=find(list(server),id);
        // Never use an orphaned secret after an opt-out, eviction or interrupted update.
        if(item==null || !item.optBoolean("remember"))return "";
        if(!id.contains(":")) return secrets.get(credential(server,id));
        if(item.optString("credentialRef").isEmpty())return "";
        String key=fingerprint(server,id);
        String value=secrets.get(boundCredential(server,id,item.getString("credentialRef")));
        return !key.isEmpty() && value.startsWith(key+":") && value.substring(65).matches("[A-Za-z0-9]{6}")
            ? value.substring(65) : "";
    }
    private void removeBound(String server,JSONObject item) {
        String ref=item.optString("credentialRef");
        if(!ref.isEmpty())secrets.remove(boundCredential(server,item.optString("id"),ref));
    }
    boolean contains(String server,String id){return find(list(server), id) != null;}
    static String displayName(JSONObject item) {
        String alias = item.optString("alias");
        return alias.isEmpty() ? item.optString("name", item.optString("id")) : alias;
    }
    static Set<String> groups(JSONObject item) {
        Set<String> names = new TreeSet<>();
        JSONArray groups = item.optJSONArray("groups");
        if (groups == null) return names;
        for (int i = 0; i < groups.length(); i++) {
            String name = groups.optString(i).trim();
            if (!name.isEmpty()) names.add(name);
        }
        return names;
    }
    static Set<String> availableGroups(JSONArray records) {
        Set<String> names = new TreeSet<>();
        for (int i = 0; i < records.length(); i++) {
            JSONObject item = records.optJSONObject(i);
            if (item != null) names.addAll(groups(item));
        }
        return names;
    }
    private JSONObject find(JSONArray records, String id) {
        for (int i = 0; i < records.length(); i++) {
            JSONObject item = records.optJSONObject(i);
            if (item != null && id.equals(item.optString("id"))) return item;
        }
        return null;
    }
    boolean deleteGroup(String server, String name) {
        if (name.isEmpty()) return true;
        JSONArray records = list(server);
        boolean changed = false;
        for (int i = 0; i < records.length(); i++) {
            JSONObject item = records.optJSONObject(i);
            if (item == null) continue;
            JSONArray groups = item.optJSONArray("groups");
            if (groups == null) continue;
            for (int j = groups.length() - 1; j >= 0; j--) {
                if (name.equals(groups.optString(j).trim())) {
                    groups.remove(j);
                    changed = true;
                }
            }
        }
        return !changed || preferences.edit().putString(key(server), records.toString()).commit();
    }

    void edit(String server, String id, String alias, Set<String> groups) {
        JSONArray records = list(server);
        JSONObject item = find(records, id);
        if (item == null) return;
        try {
            if (alias != null) item.put("alias", alias.trim());
            if (groups != null) item.put("groups", new JSONArray(groups));
        } catch (JSONException error) {
            throw new IllegalStateException(error);
        }
        preferences.edit().putString(key(server), records.toString()).apply();
    }
    void save(String server,String id,String name,String platform,boolean remember,String password)throws Exception{
        save(server,id,name,platform,remember,password,"");
    }
    void save(String server,String id,String name,String platform,boolean remember,String password,String pin)throws Exception{
        if(remember&&password.isEmpty())throw new IllegalArgumentException("Cannot remember an empty password");
        boolean domain=id.contains(":") && NativeSession.isDomainEndpoint(id);
        if(id.contains(":") && remember && !pin.matches("[0-9a-f]{64}"))throw new IllegalStateException("Missing peer key");
        boolean bind=domain||(id.contains(":") && pin.matches("[0-9a-f]{64}"));
        if(!bind){if(remember)secrets.put(credential(server,id),password);else secrets.remove(credential(server,id));}
        JSONArray old = list(server);
        JSONObject item = find(old, id);
        if (item == null) item = new JSONObject().put("id", id).put("name", id);
        if (!pin.equals(item.optString("spki")) || pin.isEmpty()) item.remove("wudesk_public_id");
        String oldRef=item.optString("credentialRef");
        String newRef = "";
        if (bind && remember) {
            newRef = java.util.UUID.randomUUID().toString();
            secrets.put(boundCredential(server, id, newRef), pin + ":" + password);
            item.put("credentialRef", newRef).put("spki", pin);
        } else {
            item.remove("credentialRef");
            item.remove("spki");
        }
        if (!domain && id.contains(":") && pin.matches("[0-9a-f]{64}")) item.put("spki",pin);
        if (!name.isEmpty() && !name.equals(id)) item.put("name", name);
        item.put("platform", platform).put("remember", remember);
        JSONArray result = new JSONArray().put(item);
        for (int i = 0; i < old.length() && result.length() < 20; i++) {
            JSONObject entry = old.optJSONObject(i);
            if (entry != null && !id.equals(entry.optString("id"))) result.put(entry);
        }
        if (!preferences.edit().putString(key(server), result.toString()).commit()) {
            if (!newRef.isEmpty()) secrets.remove(boundCredential(server, id, newRef));
            throw new IllegalStateException("Cannot save recent connection");
        }
        if (bind) secrets.remove(credential(server,id));
        if (!oldRef.isEmpty()) secrets.remove(boundCredential(server, id, oldRef));
        for (int i = 0; i < old.length(); i++) {
            JSONObject dropped = old.optJSONObject(i);
            if (dropped != null && find(result, dropped.optString("id")) == null) {
                removeBound(server, dropped);
                secrets.remove(credential(server, dropped.optString("id")));
                RemotePreviewStore.get(context).remove(server, dropped.optString("id"));
            }
        }
    }
    void metadata(String server,String id,String name,String platform,String pin,String publicId){
        JSONArray all=list(server);
        JSONObject item = find(all, id);
        if (item == null) return;
        try {
            if (!name.trim().isEmpty()) item.put("name", name.trim());
            if ("api.crossdesk.cn:9099".equalsIgnoreCase(server) && id.contains(":") &&
                    pin.matches("[0-9a-f]{64}") && pin.equals(item.optString("spki")) &&
                    publicId.matches("[0-9]{9}")) item.put("wudesk_public_id",publicId);
            item.put("platform", platform);
        } catch (JSONException ignored) { return; }
        preferences.edit().putString(key(server),all.toString()).apply();
    }
    void delete(String server,String id){
        JSONArray result=new JSONArray(),old=list(server);for(int i=0;i<old.length();i++){JSONObject entry=old.optJSONObject(i);if(entry!=null&&!id.equals(entry.optString("id")))result.put(entry);}
        if(!preferences.edit().putString(key(server),result.toString()).commit())return;
        JSONObject removed=find(old,id);if(removed!=null)removeBound(server,removed);
        secrets.remove(credential(server,id));
        deviceProfile(server, id).edit().clear().apply();
        RemotePreviewStore.get(context).remove(server,id);
    }
}
