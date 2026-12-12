package cn.crossdesk.mobile;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;

/** Local, copyable failure descriptions. Never include the target address or credentials. */
final class DirectFailure {
    private DirectFailure() {}

    static boolean offerId(String message) {
        return message.contains("\nWD-IP-MESH_UNAVAILABLE") || message.contains("\nWD-IP-DIAL_TIMEOUT") ||
               message.contains("\nWD-IP-DIAL_FAILED") || message.contains("\nWD-IP-SESSION_TIMEOUT") ||
               message.contains("\nWD-IP-NETWORK_CHANGED") || message.contains("\nWD-IP-MEDIA_PATH") ||
               message.contains("\nWD-IP-HEARTBEAT") || message.contains("\nWD-IP-DISCONNECTED");
    }

    static String describe(Context context, String target, String code) {
        String reason = switch (code) {
            case "WD-IP-MESH_UNAVAILABLE" -> "请先连接 WuDesk 内置 Tailscale，或改用设备 ID。";
            case "WD-IP-SESSION_TIMEOUT" -> "建立远控连接超时，请检查对端运行状态和网络。";
            case "WD-IP-DIAL_TIMEOUT" -> "连接电脑的直连端口超时，尚未发送密码。";
            case "WD-IP-DIAL_FAILED" -> "未能建立安全连接，请检查电脑的 IP 直连开关、端口和防火墙。";
            case "WD-IP-AUTH_RESPONSE" -> "已连到电脑，但没有收到有效的登录验证结果。";
            case "WD-IP-MEDIA_INIT" -> "密码验证已通过，远控组件初始化失败。";
            case "WD-IP-SESSION_ANSWER" -> "密码验证已通过，等待电脑建立远控会话时连接中断。";
            case "WD-IP-SESSION_PROTOCOL" -> "远控协商信息无效，请检查两端版本。";
            case "WD-IP-MEDIA_PATH" -> "远控媒体通道未能建立，请检查两端的 UDP 通信。";
            case "WD-IP-MEDIA_SECURITY" -> "远控媒体通道安全校验失败。";
            case "WD-IP-NETWORK_CHANGED" -> "连接所用的网络接口已断开，请检查 VPN 或重新连接网络。";
            case "WD-IP-ADDRESS_MISMATCH" -> "连接使用的本地地址与网络接口不匹配，请检查 VPN 路由。";
            case "WD-IP-HEARTBEAT" -> "电脑未响应连接保活请求。";
            case "WD-IP-DISCONNECTED" -> "已建立的远控会话中断。";
            default -> "IP 直连失败，请检查电脑的直连地址和网络。";
        };
        String port = target.substring(target.lastIndexOf(':') + 1);
        String endpoint = port.matches("[0-9]{1,5}") ? " · TCP " + port : "";
        String vpn = "";
        if (!MeshStatus.overlayIp(target).isEmpty()) {
            try {
                ConnectivityManager manager = context.getSystemService(ConnectivityManager.class);
                NetworkCapabilities active = manager.getNetworkCapabilities(manager.getActiveNetwork());
                if (active != null) {
                    vpn = active.hasTransport(NetworkCapabilities.TRANSPORT_VPN)
                        ? " · VPN 已启用" : " · 当前未检测到 VPN";
                }
            } catch (RuntimeException ignored) { /* Optional hint only. */ }
        }
        return reason + "\n" + code + endpoint + vpn;
    }
}
