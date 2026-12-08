#include "mesh_status.h"
#include <cassert>
int main() {
    using namespace mesh;
    assert(overlay_ipv4("100.64.0.0") && overlay_ipv4("100.127.255.255"));
    for (auto ip : {"100.128.0.1","100.63.1.2","100.64.-1.1","100.64.0.256","127.0.0.1",
                    "100.64.1.1:52888","100.064.1.1","100.64.1.", "100.64.1.1.1"})
        assert(!overlay_ipv4(ip));
    auto st = parse(R"({"BackendState":"Running","Peer":{"x":{"HostName":"office-test","Online":true,"TailscaleIPs":["fd7a::1","100.90.10.20"]},"y":{"HostName":"offline","Online":false,"TailscaleIPs":["100.65.2.9"]},"z":{"HostName":"alien","Online":true,"TailscaleIPs":["192.168.1.5"]}}})");
    assert(st.peers.size() == 1 && st.peers.front().name == "office-test" && st.peers.front().ip == "100.90.10.20");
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
    assert(login_output_url("warning: client version differs\r\n" + first) == "https://login.tailscale.com/a/example");
    assert(parse("warning: client version differs\n{\"BackendState\":\"Stopped\"}\r\n").state == "Stopped");
    for (const auto state : {"Starting", "NoState"}) {
        auto stalled = parse(nlohmann::json{{"BackendState", state},
            {"Health", {"fetch control key: context deadline exceeded"}}}.dump());
        assert(stalled.control_unreachable && stalled.peers.empty());
    }
    auto snapshot = nlohmann::json::parse(R"({"BackendState":"Running","Peer":{"a":{"HostName":"new","Online":false,"TailscaleIPs":["100.64.1.2"]}}})");
    assert(parse(snapshot.dump()).peers.empty());
    snapshot["Peer"]["a"]["Online"] = true;
    assert(parse(snapshot.dump()).peers.size() == 1);
    snapshot["Peer"]["a"]["Online"] = false;
    assert(parse(snapshot.dump()).peers.empty());
    bool malformed = false;
    try { parse("truncated"); } catch (const nlohmann::json::exception&) { malformed = true; }
    assert(malformed);
}
