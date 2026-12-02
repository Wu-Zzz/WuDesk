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
        view.set_mesh_status("无法读取内置组网服务，请检查服务是否正在运行。");
        view.set_mesh_can_login(false);
    };
    if (auto result = client.login.poll(); result && result->code != 0) {
        client.open_browser = false;
        client.login_failed = true;
    }
    if (auto result = client.status.poll()) {
        try {
            if (result->code != 0) throw std::runtime_error("status unavailable");
            auto st = parse(result->output);
            replace_peers(st.peers);
            const bool needs_login = st.state == "NeedsLogin" || st.state == "Stopped";
            view.set_mesh_can_login(needs_login && !client.login.active());
            if (st.state == "Running") {
                client.open_browser = false;
                client.login_failed = false;
                view.set_mesh_status(st.peers.empty() ? "已连接，暂时没有其他在线设备。" : "选择已开启 CrossDesk IP 直连的电脑");
            } else if (st.state == "NeedsMachineAuth") {
                view.set_mesh_status("请在 Tailscale 管理台批准此设备。");
            } else if (needs_login) {
                view.set_mesh_status(client.login_failed ? "连接失败，请确认当前用户有权操作组网服务，然后重试。" :
                    client.login.active() ? "请在浏览器完成登录，完成后会自动刷新。" : "登录后可查看在线设备。");
            } else {
                view.set_mesh_status(slint::SharedString(("组网状态：" + st.state).c_str()));
            }
            if (client.open_browser && !st.auth_url.empty()) {
                client.open_browser = false;
                if (!SDL_OpenURL(st.auth_url.c_str())) {
                    view.set_mesh_status("无法打开默认浏览器，请关闭窗口后重试。");
                }
            }
        } catch (const std::exception&) { unavailable(); }
    }
    if (view.get_mesh_panel_open() && !client.status.active() && now >= client.next) {
        client.next = now + (client.login.active() ? seconds(1) : seconds(4));
        if (!client.status.start(false)) unavailable();
    }
}
}
