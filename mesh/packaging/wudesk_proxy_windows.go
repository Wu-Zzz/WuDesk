//go:build windows

package tshttpproxy

import (
	"net"
	"net/http"
	"net/url"
	"strconv"
	"strings"

	"golang.org/x/net/http/httpproxy"
	"golang.org/x/sys/windows"
	"golang.org/x/sys/windows/registry"
)

// A Windows service's WinHTTP settings can differ from the desktop user's.
// Only use an explicitly enabled local HTTP proxy for Tailscale sign-in.
// Keep PAC, enterprise proxies and other traffic on Tailscale's WinHTTP path.
func init() {
	sysProxyFromEnv = loginProxyWindows
	sysAuthHeader = func(u *url.URL) (string, error) {
		if isLocalLoginProxy(u.Hostname()) {
			// Never send the service account's credentials to a user-run proxy.
			return "", nil
		}
		return sysAuthHeaderWindows(u)
	}
}

func isLocalLoginProxy(host string) bool {
	return strings.EqualFold(host, "localhost") || net.ParseIP(host).IsLoopback()
}

func loginProxyWindows(req *http.Request) (*url.URL, error) {
	if req.URL == nil {
		return nil, nil
	}
	switch strings.ToLower(req.URL.Hostname()) {
	case "controlplane.tailscale.com", "login.tailscale.com":
		if proxy, ok := desktopLoginProxy(req.URL); ok {
			return proxy, nil
		}
	}
	return proxyFromWinHTTPOrCache(req)
}

func desktopLoginProxy(target *url.URL) (*url.URL, bool) {
	var token windows.Token
	if windows.WTSQueryUserToken(windows.WTSGetActiveConsoleSessionId(), &token) != nil {
		return nil, false
	}
	defer token.Close()
	user, err := token.GetTokenUser()
	if err != nil {
		return nil, false
	}
	settings, err := registry.OpenKey(registry.USERS, user.User.Sid.String()+
		`\Software\Microsoft\Windows\CurrentVersion\Internet Settings`, registry.QUERY_VALUE)
	if err != nil {
		return nil, false
	}
	defer settings.Close()
	enabled, _, err := settings.GetIntegerValue("ProxyEnable")
	if err != nil || enabled != 1 {
		return nil, false
	}
	if pac, _, _ := settings.GetStringValue("AutoConfigURL"); pac != "" {
		return nil, false
	}
	server, _, _ := settings.GetStringValue("ProxyServer")
	bypass, _, _ := settings.GetStringValue("ProxyOverride")
	return localProxyForURL(target, server, bypass)
}

func localProxyForURL(target *url.URL, server, bypass string) (*url.URL, bool) {
	endpoint := ""
	for _, entry := range strings.Split(server, ";") {
		protocol, addr, qualified := strings.Cut(strings.TrimSpace(entry), "=")
		if !qualified {
			endpoint = protocol
		} else if strings.EqualFold(protocol, target.Scheme) {
			endpoint = addr
			break
		}
	}
	endpoint = strings.TrimPrefix(endpoint, "http://")
	host, port, err := net.SplitHostPort(endpoint)
	n, portErr := strconv.Atoi(port)
	if err != nil || !isLocalLoginProxy(host) || portErr != nil || n < 1 || n > 65535 {
		return nil, false
	}
	config := httpproxy.Config{HTTPProxy: "http://" + endpoint, HTTPSProxy: "http://" + endpoint,
		NoProxy: strings.ReplaceAll(bypass, ";", ",")}
	proxy, err := config.ProxyFunc()(target)
	return proxy, err == nil
}
