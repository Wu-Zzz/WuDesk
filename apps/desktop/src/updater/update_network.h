#pragma once

#include <httplib.h>
#if defined(__APPLE__)
#include <CFNetwork/CFNetwork.h>
#endif

namespace crossdesk::updater {

// Resolve each origin separately so macOS proxy exceptions still apply to
// GitHub's asset host. Leave TLS and certificate checks with the HTTPS client.
inline void ConfigureUpdateNetwork(httplib::Client& client, const char* origin) {
#if defined(__APPLE__)
  auto url = CFURLCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(origin),
                                  std::char_traits<char>::length(origin), kCFStringEncodingUTF8, nullptr);
  if (!url) return;
  auto settings = CFNetworkCopySystemProxySettings();
  auto routes = settings ? CFNetworkCopyProxiesForURL(url, settings) : nullptr;
  char host[1024]{};
  int port = 0;
  if (routes && CFArrayGetCount(routes) > 0) {
    auto route = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(routes, 0));
    auto type = CFDictionaryGetValue(route, kCFProxyTypeKey);
    if (type && (CFEqual(type, kCFProxyTypeHTTPS) || CFEqual(type, kCFProxyTypeHTTP))) {
      auto name = static_cast<CFStringRef>(CFDictionaryGetValue(route, kCFProxyHostNameKey));
      auto number = static_cast<CFNumberRef>(CFDictionaryGetValue(route, kCFProxyPortNumberKey));
      if (name && number && CFStringGetCString(name, host, sizeof(host), kCFStringEncodingUTF8))
        CFNumberGetValue(number, kCFNumberIntType, &port);
    }
  }
  if (routes) CFRelease(routes);
  if (settings) CFRelease(settings);
  CFRelease(url);
  if (host[0] && port > 0 && port <= 65535) client.set_proxy(host, port);
#else
  (void)client;
  (void)origin;
#endif
}

}  // namespace crossdesk::updater
