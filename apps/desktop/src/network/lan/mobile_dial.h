#pragma once
#include "lan_session_manager.h"
#include "overlay_ipv4.h"

namespace crossdesk::lan {
// An Android VPN can still be bringing up the route on the first socket.
// Never repeat an authentication request or retry a trust failure.
inline bool RetryMobileDial(const Session& s, const std::string& reason) {
  // A cold VPN may consume one dial timeout before the first TCP handshake.
  // Allow one more pre-auth connection failure, never a third timeout window.
  const bool timeout = reason == "Timeout" || reason == "ConnectionTimeout";
  const bool failed = reason == "ConnectionFailed" || reason.rfind("ConnectionFailed: ", 0) == 0;
  return !s.incoming && !s.closing && s.phase == Session::Connecting &&
         s.auth_request.empty() && !s.password.empty() &&
         ((timeout && s.dial_retries == 0) || (failed && s.dial_retries < 2)) &&
         mesh::overlay_ipv4(s.target.address);
}

// Only emit our own constants. Transport errors and peer messages may contain
// addresses, request IDs or text the other end supplied.
inline std::string MobileFailureCode(const Session& s) {
  const auto& error = s.error;
  if (error == "InterfaceRemoved") return "NETWORK_CHANGED";
  if (error == "UnsupportedNetworkPath") return "ADDRESS_MISMATCH";
  if (error == "IceConnectionTimeout" || error == "NetworkPolicyFailed") return "MEDIA_PATH";
  if (error == "DtlsHandshakeFailed" || error == "RequiredCryptoUnsupported" ||
      error == "FingerprintMismatch" || error == "SrtpInstallFailed" ||
      error == "SrtpKeyExportFailed") return "MEDIA_SECURITY";
  if (error == "InvalidSignal") return "SESSION_PROTOCOL";
  if (error == "HeartbeatTimeout") return "HEARTBEAT";
  switch (s.closed_from) {
    case Session::Connecting:
      if (error == "Timeout" || error == "ConnectionTimeout") return "DIAL_TIMEOUT";
      return "DIAL_FAILED";
    case Session::AwaitAuthResult: return "AUTH_RESPONSE";
    case Session::Preparing: return "MEDIA_INIT";
    case Session::AwaitAnswer: return "SESSION_ANSWER";
    case Session::Negotiating: return "MEDIA_PATH";
    case Session::Connected: return "DISCONNECTED";
    default: return "SESSION_FAILED";
  }
}
}  // namespace crossdesk::lan
