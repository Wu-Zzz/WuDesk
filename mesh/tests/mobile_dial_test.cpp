#include "mobile_dial.h"
#include <cassert>
#include <iostream>
using namespace crossdesk::lan;
int main() {
  Session s;
  s.target.address = "100.67.100.19";
  s.password = "dummy1";
  assert(RetryMobileDial(s,"ConnectionFailed: refused"));
  assert(RetryMobileDial(s,"Timeout"));
  for (auto e : {"Busy","HostKeyChanged:abc","InvalidCertificate","AuthenticationRateLimited",
                 "InvalidCredentials","UnsupportedNetworkPath","IncompatibleProtocol"})
    assert(!RetryMobileDial(s,e));
  s.dial_retried = true;
  assert(!RetryMobileDial(s,"ConnectionTimeout"));
  s.dial_retried = false;
  s.auth_request = "already-sent";
  assert(!RetryMobileDial(s,"Timeout"));
  s.auth_request.clear();
  s.target.address = "192.168.0.3";
  assert(!RetryMobileDial(s,"Timeout"));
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
  std::cout << "Mobile retry and error stage checks passed\n";
}
