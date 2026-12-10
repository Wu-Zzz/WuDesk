//go:build windows || darwin

package netns

import (
	"net"
	"net/netip"
	"strings"
)

// Only the embedded daemon's own underlay sockets use this policy. Never
// change the OS route table, a user's proxy, or a different VPN interface.
var wuFakeRange = netip.MustParsePrefix("198.18.0.0/15")

func wuProxyTunnel(index int) bool {
	if index <= 0 {
		return false
	}
	nic, err := net.InterfaceByIndex(index)
	if err != nil {
		return false
	}
	name := strings.ToLower(nic.Name)
	if strings.Contains(name, "mihomo") || strings.Contains(name, "clash") {
		return true
	}
	if !strings.HasPrefix(name, "utun") {
		return false
	}
	addrs, _ := nic.Addrs()
	for _, a := range addrs {
		if ip, ok := a.(*net.IPNet); ok {
			if v, ok := netip.AddrFromSlice(ip.IP); ok && wuFakeRange.Contains(v.Unmap()) {
				return true
			}
		}
	}
	return false
}

// A synthetic DNS result only makes sense inside the proxy that issued it.
func wuSyntheticTarget(address string) bool {
	addr, err := parseAddress(address)
	return err == nil && wuFakeRange.Contains(addr.Unmap())
}
