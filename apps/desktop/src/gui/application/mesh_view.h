#pragma once
#include "mesh_client.h"
#include "crossdesk_ui.h"

namespace mesh {
template<class Window>
void refresh(Client& client, Window& view) {
    using namespace std::chrono;
    const auto now = steady_clock::now();
    auto replace_peers = [&](const std::vector<Peer>& peers) {
        if (client.displayed == peers) return;
        auto model = std::make_shared<slint::VectorModel<crossdesk::ui::MeshPeer>>();
        for (const auto& p : peers) {
            crossdesk::ui::MeshPeer row{};
            row.name = slint::SharedString(p.name.c_str());
            row.ip = slint::SharedString(p.ip.c_str());
            model->push_back(row);
        }
        view.set_mesh_peers(model);
        client.displayed = peers;
    };
    auto unavailable = [&] {
        replace_peers({});
        view.set_mesh_status("Tailscale 服务不可用，请检查服务是否正在运行。");
        view.set_mesh_can_login(false);
    };
    auto open_login = [&](const std::string& url) {
        if (!client.open_browser || url.empty()) return;
        client.open_browser = false;
        client.pending_url = url;
        client.open_pending();
    };
    auto login_result = client.login.poll();
    if (client.open_browser)
        open_login(login_output_url(login_result ? login_result->output : client.login.output()));
    if (login_result && login_result->code != 0) {
        client.open_browser = false;
        client.login_failed = true;
        client.failure_message = login_failure(login_result->output);
        client.pending_url.clear();
    }
    if (auto result = client.status.poll()) {
        try {
            if (result->code != 0) throw std::runtime_error("status unavailable");
            auto st = parse(result->output);
            replace_peers(st.peers);
            const bool needs_login = st.state == "NeedsLogin" || st.state == "Stopped";
            view.set_mesh_can_login(needs_login && !client.login.active());
            if (!needs_login) client.pending_url.clear();
            if (st.state == "Running") {
                client.open_browser = false;
                client.login_failed = false;
                const auto label = "Tailscale 已连接 · " + std::to_string(st.peers.size()) + " 台在线设备";
                view.set_mesh_status(slint::SharedString(label.c_str()));
            } else if (st.state == "NeedsMachineAuth") {
                view.set_mesh_status("请在 Tailscale 管理台批准此设备。");
            } else if (needs_login) {
                open_login(st.auth_url);
                const char* message = st.state == "Stopped" ? "Tailscale 已停止" : "Tailscale 未登录";
                if (client.login_failed)
                    message = client.failure_message.empty() ? "无法启动 Tailscale 登录命令，请确认安装完整。" : client.failure_message.c_str();
                else if (client.browser_failed && !client.pending_url.empty())
                    message = "浏览器未打开，请复制登录链接到浏览器。";
                else if (!client.pending_url.empty())
                    message = "请在浏览器完成登录，也可以复制登录链接。";
                else if (client.login.active() && now - client.login_started >= seconds(12))
                    message = "还没有收到授权链接。正在等待 Tailscale 登录服务器响应。";
                else if (client.login.active())
                    message = "正在向 Tailscale 获取登录链接…";
                view.set_mesh_status(message);
            } else {
                view.set_mesh_status(st.state == "Starting" ? "Tailscale 正在连接…" : "Tailscale 正在初始化…");
            }
        } catch (const std::exception&) { unavailable(); }
    }
    view.set_mesh_has_login_url(!client.pending_url.empty());
    if (view.get_mesh_panel_open() && !client.status.active() && now >= client.next) {
        client.next = now + (client.login.active() ? seconds(1) : seconds(4));
        if (!client.status.start(false)) unavailable();
    }
}
}
