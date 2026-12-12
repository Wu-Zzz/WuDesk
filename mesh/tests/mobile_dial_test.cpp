#include "mesh_dial.h"
#include "mobile_dial.h"
#include <cassert>
#include <iostream>
using namespace crossdesk::lan;
int main() {
  auto RetryMobileDial = [](const Session& s, const std::string& reason) {
    return RetryMeshDial(s, reason, true);
  };
  Session s;
  s.target.address = "100.67.100.19";
  s.password = "dummy1";
  assert(RetryMobileDial(s,"ConnectionFailed: refused"));
  assert(RetryMobileDial(s,"Timeout"));
  assert(RetryMeshDial(s, "ConnectionTimeout", false));
  assert(RetryMeshDial(s, "ConnectionFailed: reset", false));
  s.incoming = true;
  assert(!RetryMeshDial(s, "Timeout", false));
  s.incoming = false;
  s.closing = true;
  assert(!RetryMeshDial(s, "Timeout", false));
  s.closing = false;
  s.observed_host_key = "changed";
  assert(!RetryMeshDial(s, "ConnectionFailed", false));
  s.observed_host_key.clear();
  s.retry_dial_at = std::chrono::steady_clock::now();
  assert(!RetryMeshDial(s, "Timeout", false));
  s.retry_dial_at = {};
  for (auto e : {"Busy","HostKeyChanged:abc","InvalidCertificate","AuthenticationRateLimited",
                 "InvalidCredentials","UnsupportedNetworkPath","IncompatibleProtocol"}) {
    assert(!RetryMobileDial(s,e));
    assert(!RetryMeshDial(s, e, false));
  }
  s.dial_retries = 1;
  assert(!RetryMeshDial(s, "ConnectionTimeout", false));
  assert(!RetryMeshDial(s, "ConnectionFailed: reset", false));
  assert(!RetryMobileDial(s,"ConnectionTimeout"));
  assert(RetryMobileDial(s,"ConnectionFailed: reset"));
  assert(!RetryMobileDial(s,"InvalidCertificate"));
  s.dial_retries = 2;
  assert(!RetryMobileDial(s,"ConnectionFailed: reset"));
  s.dial_retries = 0;
  s.auth_request = "already-sent";
  assert(!RetryMobileDial(s,"Timeout"));
  assert(!RetryMeshDial(s, "ConnectionFailed", false));
  s.auth_request.clear();
  for (const auto address : {"192.168.0.3","100.63.255.255","100.128.0.1","example.org"}) {
    s.target.address = address;
    assert(!RetryMobileDial(s,"Timeout"));
    assert(!RetryMeshDial(s, "Timeout", false));
  }
  s.target.address = "100.67.100.19";
  s.phase = Session::AwaitAuthResult;
  assert(!RetryMobileDial(s,"Timeout"));
  s.closed_from = Session::AwaitAnswer;
  s.error = "ConnectionClosed";
  assert(MobileFailureCode(s) == "SESSION_ANSWER");
  s.closed_from = Session::Connecting;
  s.error = "untrusted detail";
  assert(MobileFailureCode(s) == "DIAL_FAILED");
  s.error = "Timeout";
  assert(MobileFailureCode(s) == "DIAL_TIMEOUT");
  s.error = "InterfaceRemoved";
  assert(MobileFailureCode(s) == "NETWORK_CHANGED");
  std::cout << "Desktop and mobile retry and error stage checks passed\n";
}
