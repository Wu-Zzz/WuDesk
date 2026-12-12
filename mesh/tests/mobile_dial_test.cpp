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
  s.dial_retries = 1;
  assert(!RetryMobileDial(s,"ConnectionTimeout"));
  assert(RetryMobileDial(s,"ConnectionFailed: reset"));
  assert(!RetryMobileDial(s,"InvalidCertificate"));
  s.dial_retries = 2;
  assert(!RetryMobileDial(s,"ConnectionFailed: reset"));
  s.dial_retries = 0;
  s.auth_request = "already-sent";
  assert(!RetryMobileDial(s,"Timeout"));
  s.auth_request.clear();
  for (const auto address : {"192.168.0.3","100.63.255.255","100.128.0.1","example.org"}) {
    s.target.address = address;
    assert(!RetryMobileDial(s,"Timeout"));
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
  std::cout << "Mobile retry and error stage checks passed\n";
}
