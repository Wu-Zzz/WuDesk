#pragma once
#include "lan_session_manager.h"
#include "overlay_ipv4.h"

namespace crossdesk::lan {
// The first socket can fail while Tailscale refreshes a stale UDP mapping.
// Retry only an outgoing, pre-authentication dial, keeping its TLS pin.
inline bool RetryMeshDial(const Session& s, const std::string& reason, bool mobile) {
  if (s.incoming || s.closing || s.phase != Session::Connecting ||
      !s.auth_request.empty() || s.password.empty() || !s.observed_host_key.empty() ||
      s.retry_dial_at != std::chrono::steady_clock::time_point{} ||
      !mesh::overlay_ipv4(s.target.address)) return false;
  const bool timeout = reason == "Timeout" || reason == "ConnectionTimeout";
  const bool failed = reason == "ConnectionFailed" || reason.rfind("ConnectionFailed: ", 0) == 0;
  // Android also allows one further pre-auth reset after cold VPN startup.
  return (timeout && s.dial_retries == 0) || (failed && s.dial_retries < (mobile ? 2 : 1));
}
}  // namespace crossdesk::lan
