#include "mesh_local.h"
#include "mesh_status.h"
#include <cassert>
int main() {
    using namespace mesh;
    using crossdesk::lan::InterfaceKind;
    std::vector<crossdesk::lan::Interface> interfaces{
        {"192.168.8.5", 0, 24, InterfaceKind::Physical},
        {"10.0.1.1", 0, 8, InterfaceKind::Other}};
    assert(on_local_network("192.168.8.50", interfaces));
    for (const auto* rejected : {"192.168.8.5","192.168.9.50","100.80.1.3","10.1.1.2","host.test",""})
        assert(!on_local_network(rejected, interfaces));
    struct Saved { struct { std::string address; unsigned port; std::string fingerprint, public_id; } lan; };
    const std::string pin(64, 'a'), targetIp = "100.80.1.3";
    std::vector<std::pair<int, Saved>> history{{1, {{targetIp, 52888, pin, "123456789"}}}};
    assert(known_public_id(history, targetIp, 52888, pin) == "123456789");
    assert(known_public_id(history, targetIp, 52889, pin).empty());
    assert(known_public_id(history, targetIp, 52888, "").empty());
    assert(known_public_id(history, targetIp, 52888, std::string(64,'b')).empty());
    assert(known_public_id(history, "100.80.1.4", 52888, pin).empty());
    history.insert(history.begin(), {2, {{targetIp, 52888, pin, "old"}}});
    assert(known_public_id(history, targetIp, 52888, pin).empty());
    history.front().second.lan = {"192.168.1.2",52888,pin,"123456789"};
    assert(known_public_id(history, "192.168.1.2", 52888, pin).empty());
    assert(transport_failure("ConnectionFailed: unreachable"));
    for (auto e : {"InvalidCredentials","FingerprintMissing","HostKeyChanged","Busy","InvalidCertificate"})
        assert(!transport_failure(e));
    assert(probe_timed_out(1, "ping timed out\nno reply"));
    assert(!probe_timed_out(1, "pong from peer via DERP(hkg)\nping timed out"));
    assert(!probe_timed_out(0, "ping timed out\npong from peer"));
    assert(!probe_timed_out(-1, "service unavailable"));
    assert(overlay_ipv4("100.64.0.0") && overlay_ipv4("100.127.255.255"));
    for (auto ip : {"100.128.0.1","100.63.1.2","100.64.-1.1","100.64.0.256","127.0.0.1",
                    "100.64.1.1:52888","100.064.1.1","100.64.1.", "100.64.1.1.1"})
        assert(!overlay_ipv4(ip));
    auto st = parse(R"({"BackendState":"Running","Peer":{"x":{"HostName":"office-test","Online":true,"TailscaleIPs":["fd7a::1","100.90.10.20"]},"y":{"HostName":"offline","Online":false,"TailscaleIPs":["100.65.2.9"]},"z":{"HostName":"alien","Online":true,"TailscaleIPs":["192.168.1.5"]}}})");
    assert(st.peers.size() == 2 && st.peers.front().online && st.peers.front().name == "office-test" && st.peers.front().ip == "100.90.10.20");
    assert(!st.peers.back().online && st.peers.back().name == "offline" && st.peers.back().ip == "100.65.2.9");
    for (auto url : {"file:///tmp/test","https://login.tailscale.com.attacker.invalid/auth",
                     "https://login.tailscale.com@attacker.invalid/auth", "https://login.tailscale.com/\n"})
        assert(!login_url(url));
    st = parse(R"({"BackendState":"NeedsLogin","AuthURL":"https://login.tailscale.com/a/example","Peer":null})");
    assert(!st.auth_url.empty() && st.peers.empty());
    assert(parse(R"({"BackendState":"Stopped","Peer":null})").peers.empty());
    const std::string first = "{\n\t\"AuthURL\": \"https://login.tailscale.com/a/example\"\n}\n";
    assert(login_output_url(first.substr(0, first.size()-2)).empty());
    assert(login_output_url(first + "{\"BackendState\":\"Running\"}\n") == "https://login.tailscale.com/a/example");
    assert(login_output_url("{\"AuthURL\":\"https://example.com\"}\n").empty());
    assert(login_output_url("{\"BackendState\":\"Starting\"}\n" + first) == "https://login.tailscale.com/a/example");
    assert(login_output_url("{\"AuthURL\":null}\n" + first.substr(0, first.size()-2)).empty());
    assert(login_output_url("warning: client version differs\r\n" + first) == "https://login.tailscale.com/a/example");
    assert(parse("warning: client version differs\n{\"BackendState\":\"Stopped\"}\r\n").state == "Stopped");
    for (const auto state : {"Starting", "NoState"}) {
        auto stalled = parse(nlohmann::json{{"BackendState", state},
            {"Health", {"fetch control key: context deadline exceeded"}}}.dump());
        assert(stalled.control_unreachable && stalled.peers.empty());
    }
    for (const auto state : {"NoState", "Starting"}) {
        nlohmann::json data{{"BackendState",state},{"HaveNodeKey",true}};
        assert(!parse(data.dump()).can_connect(true));
        data["Health"] = {"Unable to connect to the Tailscale coordination server"};
        assert(!parse(data.dump()).can_connect(true));
        data["AuthURL"] = "https://login.tailscale.com/a/example";
        assert(parse(data.dump()).can_connect(false));
        data.erase("AuthURL");
        data.erase("HaveNodeKey");
        assert(!parse(data.dump()).can_connect(true));
        data.erase("Health");
        assert(!parse(data.dump()).can_connect(false));
        assert(parse(data.dump()).can_connect(true));
    }
    for (const auto state : {"NeedsLogin","Stopped"})
        assert(parse(nlohmann::json{{"BackendState",state},{"HaveNodeKey",true}}.dump()).can_connect(false));
    assert(!parse("{\"BackendState\":\"NeedsMachineAuth\"}").can_connect(true));
    auto active = nlohmann::json::parse(R"({"BackendState":"Running","Peer":{"a":{"TailscaleIPs":["100.64.1.2"],"Relay":"lax"}}})");
    auto& route = active["Peer"]["a"];
    assert(parse(active.dump()).peers.front().path.empty());
    route["Active"] = true;
    // A failed cold dial can set Active and Relay without receiving a single packet.
    assert(parse(active.dump()).peers.front().path.empty());
    active["AuthURL"] = nullptr;
    route["HostName"] = nullptr;
    route["Online"] = true;
    active["Health"] = {"Unable to connect to the Tailscale coordination server"};
    const auto stale = parse(active.dump()).peers.front();
    assert(!stale.known && !stale.online && stale.name == "100.64.1.2");
    active.erase("Health");
    assert(parse(active.dump()).peers.front().online);
    route["PeerRelay"] = "another";
    assert(parse(active.dump()).peers.front().path == "节点中继");
    route["CurAddr"] = "192.168.0.5:41641";
    assert(parse(active.dump()).peers.front().path == "直连");
    auto snapshot = nlohmann::json::parse(R"({"BackendState":"Running","Peer":{"a":{"HostName":"new","Online":false,"TailscaleIPs":["100.64.1.2"]}}})");
    const auto offline = parse(snapshot.dump()).peers;
    assert(offline.size() == 1 && !offline.front().online);
    snapshot["Peer"]["a"]["Online"] = true;
    const auto online = parse(snapshot.dump()).peers;
    assert(online.size() == 1 && online.front().online && online != offline);
    snapshot["Peer"]["a"]["Online"] = false;
    assert(parse(snapshot.dump()).peers == offline);
    snapshot["Peer"]["a"].erase("Online");
    auto unknown = parse(snapshot.dump()).peers;
    assert(!unknown.front().known && !unknown.front().online && unknown != offline);
    auto& peer = snapshot["Peer"]["a"];
    peer["Online"] = false;
    peer["Active"] = true;
    assert(parse(snapshot.dump()).peers == offline);
    peer["LastHandshake"] = "2026-01-01T08:00:00.123456+08:00";
    constexpr std::time_t stamp = 1767225600;
    auto recent = parse(snapshot.dump(), stamp+179).peers;
    assert(recent.front().recent && !recent.front().online && recent != offline);
    assert(parse(snapshot.dump(), stamp+180).peers == offline);
    assert(parse(snapshot.dump(), stamp-1).peers == offline);
    assert(recent_handshake("2025-12-31T19:00:00-05:00", stamp));
    assert(recent_handshake("2026-01-01T00:00:00Z", stamp));
    for (auto bad : {"0001-01-01T00:00:00Z", "2026-01-01T00:00:00.", "2026-01-01T00:00:00+00:99"})
        assert(!recent_handshake(bad, stamp));
    snapshot["BackendState"] = "Stopped";
    assert(parse(snapshot.dump()).peers.empty());
    bool malformed = false;
    try { parse("truncated"); } catch (const nlohmann::json::exception&) { malformed = true; }
    assert(malformed);
}
