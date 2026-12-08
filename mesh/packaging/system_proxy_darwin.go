//go:build darwin && cgo

// WuDesk: resolve the system HTTPS route for login requests, including
// launchd jobs that do not inherit the user's proxy environment variables.
package tshttpproxy

/*
#cgo LDFLAGS: -framework CoreFoundation -framework CFNetwork
#include <CoreFoundation/CoreFoundation.h>
#include <CFNetwork/CFNetwork.h>
#include <stdlib.h>
#include <string.h>

static int loginProxy(const char *urlText, char *host, size_t capacity) {
    CFURLRef url = CFURLCreateWithBytes(NULL, (const UInt8 *)urlText, strlen(urlText),
                                       kCFStringEncodingUTF8, NULL);
    if (!url) return 0;
    CFDictionaryRef settings = CFNetworkCopySystemProxySettings();
    CFArrayRef routes = settings ? CFNetworkCopyProxiesForURL(url, settings) : NULL;
    int port = 0;
    if (routes && CFArrayGetCount(routes) > 0) {
        CFDictionaryRef route = (CFDictionaryRef)CFArrayGetValueAtIndex(routes, 0);
        CFStringRef kind = (CFStringRef)CFDictionaryGetValue(route, kCFProxyTypeKey);
        if (kind && (CFEqual(kind, kCFProxyTypeHTTP) || CFEqual(kind, kCFProxyTypeHTTPS))) {
            CFStringRef name = (CFStringRef)CFDictionaryGetValue(route, kCFProxyHostNameKey);
            CFNumberRef number = (CFNumberRef)CFDictionaryGetValue(route, kCFProxyPortNumberKey);
            if (name && number && CFStringGetCString(name, host, capacity, kCFStringEncodingUTF8))
                CFNumberGetValue(number, kCFNumberIntType, &port);
        }
    }
    if (routes) CFRelease(routes);
    if (settings) CFRelease(settings);
    CFRelease(url);
    return port;
}
*/
import "C"

import (
	"net"
	"net/http"
	"net/url"
	"strconv"
	"strings"
	"unsafe"
)

func init() {
	sysProxyFromEnv = macLoginProxy
}

func macLoginProxy(r *http.Request) (*url.URL, error) {
	addr := r.URL
	switch strings.ToLower(addr.Hostname()) {
	case "controlplane.tailscale.com", "login.tailscale.com":
	default:
		return nil, nil
	}
	target := C.CString(addr.Scheme + "://" + addr.Host + "/")
	defer C.free(unsafe.Pointer(target))
	var host [1024]C.char
	port := int(C.loginProxy(target, &host[0], C.size_t(len(host))))
	if port < 1 || port > 65535 {
		return nil, nil
	}
	return &url.URL{Scheme: "http", Host: net.JoinHostPort(C.GoString(&host[0]), strconv.Itoa(port))}, nil
}
