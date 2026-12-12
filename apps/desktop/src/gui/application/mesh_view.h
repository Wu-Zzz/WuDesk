#pragma once
#include "mesh_client.h"
#include "crossdesk_ui.h"

namespace mesh {
template<class Window>
void refresh(Client& client, Window& view) {
    using namespace std::chrono;
    const auto now = steady_clock::now();
#ifdef _WIN32
    if (client.repair && WaitForSingleObject(client.repair, 0) != WAIT_TIMEOUT) {
        DWORD code = 1;
        client.repair_failed = !GetExitCodeProcess(client.repair, &code) || code != 0;
        CloseHandle(client.repair);
        client.repair = nullptr;
        client.next = {};
    }
    client.session.maintain();
#endif
    auto replace_peers = [&](const std::vector<Peer>& peers) {
        if (client.displayed == peers) return;
        auto model = std::make_shared<slint::VectorModel<crossdesk::ui::MeshPeer>>();
        for (const auto& p : peers) {
            crossdesk::ui::MeshPeer row{};
            row.name = slint::SharedString(p.name.c_str());
            row.ip = slint::SharedString(p.ip.c_str());
            row.online = p.online;
            row.recent = p.recent;
            row.known = p.known;
            model->push_back(row);
        }
        view.set_mesh_peers(model);
        client.displayed = peers;
    };
#ifdef _WIN32
    if (view.get_mesh_panel_open() && (client.repair || now >= client.next)) {
        const bool missing = WindowsSession::missing_service();
        view.set_mesh_can_repair(!client.repair && missing);
        if (client.repair || missing) {
            client.login.cancel();
            client.status.cancel();
            client.open_browser = false;
            client.pending_url.clear();
            client.initializing_since = {};
            replace_peers({});
            view.set_mesh_has_login_url(false);
            view.set_mesh_can_login(false);
            view.set_mesh_status(client.repair ? "正在安装内置组网服务…" :
                client.repair_failed ? "未完成安装。请允许管理员授权后重试，或覆盖安装 WuDesk。" :
                "未检测到 Tailscale 服务。可以安装 WuDesk 内置组网服务，Windows 将请求管理员授权。");
            client.next = now + seconds(2);
            return;
        }
        client.repair_failed = false;
    }
#endif
    if (const auto result = client.probe.poll()) {
        client.probe_timed_out = mesh::probe_timed_out(result->code, result->output);
    }
#ifdef __APPLE__
    // Cancel work owned by the previous provider before polling any result.
    // A delayed AuthURL must never reopen an old account after a VPN switch.
    if (now >= client.next_provider_check &&
        (view.get_mesh_panel_open() || client.login.active() || client.status.active() ||
         client.probe.active() || now < client.watch_path_until)) {
        client.next_provider_check = now + milliseconds(500);
        const bool system = use_system_tailscale();
        if (client.system != system) {
            client.next = {};
            client.login.cancel();
            client.status.cancel();
            client.cancel_probe();
            client.system = system;
            client.open_browser = false;
            client.pending_url.clear();
            client.login_failed = false;
            client.initializing_since = {};
            replace_peers({});
            view.set_mesh_can_login(false);
            view.set_mesh_status("正在刷新 Tailscale 设备…");
        }
        view.set_mesh_source(system ? "系统 Tailscale VPN · " : "WuDesk 内置 · ");
    }
#endif
    auto unavailable = [&] {
        client.initializing_since = {};
        replace_peers({});
        view.set_mesh_status("Tailscale 服务不可用，请检查服务是否正在运行。");
        if (client.system) view.set_mesh_status("请先断开系统 Tailscale VPN，WuDesk 将使用内置组网。");
        view.set_mesh_can_login(false);
    };
    auto open_login = [&](const std::string& url) {
        if (!client.open_browser || url.empty()) return;
        client.open_browser = false;
        client.pending_url = url;
        if (view.get_mesh_panel_open()) client.open_pending();
    };
    if (!view.get_mesh_panel_open()) client.initializing_since = {};
    auto login_result = client.login.poll();
    if (client.open_browser)
        open_login(login_output_url(login_result ? login_result->output : client.login.output()));
    if (login_result && login_result->code != 0) {
        client.open_browser = false;
        client.login_failed = client.pending_url.empty();
        client.failure_message = login_failure(login_result->output);
    }
    if (auto result = client.status.poll()) {
        try {
            if (result->code != 0) throw std::runtime_error("status unavailable");
            auto st = parse(result->output);
            replace_peers(st.peers);
            const bool initializing = st.initializing();
            if (!initializing) client.initializing_since = {};
            else if (client.initializing_since == steady_clock::time_point{}) client.initializing_since = now;
            const bool stalled = initializing && now - client.initializing_since >= seconds(12);
            const bool can_connect = st.can_connect(stalled);
            view.set_mesh_can_login(!client.system && !client.login.active() && can_connect);
            if (!can_connect && !client.login.active()) client.pending_url.clear();
            if (st.state == "Running") {
                client.open_browser = false;
                client.pending_url.clear();
                client.login_failed = false;
                const auto online = std::count_if(st.peers.begin(), st.peers.end(),
                                                  [](const Peer& peer) { return peer.online; });
                const auto label = "Tailscale 已连接 · " + std::to_string(st.peers.size()) +
                                   " 台设备 · " + std::to_string(online) + " 台报告在线";
                view.set_mesh_status(slint::SharedString((st.control_unreachable
                    ? "控制服务器不可达，设备列表可能已过期" : label).c_str()));
            } else if (client.system) {
                view.set_mesh_status("请先断开系统 Tailscale VPN，WuDesk 将使用内置组网。");
            } else if (st.state == "NeedsMachineAuth") {
                view.set_mesh_status("请在 Tailscale 管理台批准此设备。");
            } else if (can_connect || (initializing && client.login.active())) {
                open_login(st.auth_url);
                const char* message = st.state == "Stopped" ? "Tailscale 已停止" : "Tailscale 未登录";
                if (st.control_unreachable && st.auth_url.empty() && client.pending_url.empty())
                    message = "无法连接 Tailscale 控制服务器，正在等待网络恢复。";
                else if (client.login_failed)
                    message = client.failure_message.empty() ? "无法启动 Tailscale 登录命令，请确认安装完整。" : client.failure_message.c_str();
                else if (client.browser_failed && !client.pending_url.empty())
                    message = "浏览器未打开，请复制登录链接到浏览器。";
                else if (!client.pending_url.empty())
                    message = "请在浏览器完成登录，也可以复制登录链接。";
                else if (client.login.active() && now - client.login_started >= seconds(12))
                    message = "还没有收到授权链接。正在等待 Tailscale 登录服务器响应。";
                else if (client.login.active())
                    message = "正在向 Tailscale 获取登录链接…";
                else if (initializing)
                    message = "Tailscale 正在初始化，可等待或连接账户。";
                view.set_mesh_status(message);
            } else if (initializing) {
                view.set_mesh_status(st.control_unreachable ? "无法连接 Tailscale 控制服务器，正在等待网络恢复。" :
                    st.have_node_key ? "已保留设备身份，正在等待 Tailscale 组网就绪…" : "Tailscale 正在连接…");
            } else {
                view.set_mesh_status("无法识别 Tailscale 状态，请刷新。");
            }
        } catch (const std::exception&) { unavailable(); }
    }
    view.set_mesh_has_login_url(!client.pending_url.empty());
    if ((view.get_mesh_panel_open() || now < client.watch_path_until) && !client.status.active() && now >= client.next) {
        client.next = now + (client.login.active() ? seconds(1) : seconds(2));
        if (!client.status.start(false)) unavailable();
    }
}
}
