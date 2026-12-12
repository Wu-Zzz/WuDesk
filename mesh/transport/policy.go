// Compiled into WuDesk's bundled Tailscale transport.
package magicsock

import (
	"crypto/sha256"
	"encoding/hex"
	"time"

	"tailscale.com/tailcfg"
	"tailscale.com/tstime/mono"
	"tailscale.com/types/key"
)

// Empty pins allow direct UDP only. A node rename, endpoint or key rotation
// must not transfer relay trust to a different device.
const wuRelayDigest = "@RELAY_SHA256@"

func wuPinnedRelay(id tailcfg.StableNodeID, digest string) bool {
	if id == "" || digest == "" {
		return false
	}
	h := sha256.Sum256([]byte(id))
	return hex.EncodeToString(h[:]) == digest
}

func (r *relayManager) wuAllows(k key.NodePublic) bool {
	pin := r.wuAllowed.Load()
	return pin != nil && *pin == k && !k.IsZero()
}

// A Geneve packet is usable only after the locally authorized relay allocated
// this exact endpoint and VNI and the encrypted probe succeeded.
func (c *Conn) wuPathAllowed(addr epAddr) bool {
	if !addr.vni.IsSet() {
		return addr.isDirect()
	}
	k, ok := c.wuPaths.Load(addr)
	return ok && c.relayManager.wuAllows(k.(key.NodePublic))
}

func (de *endpoint) wuRefreshDueLocked(now mono.Time) bool {
	if de.isWireguardOnly || de.expired || de.disco.Load() == nil {
		return false
	}
	if de.bestAddr.isDirect() && now.Before(de.trustBestAddrUntil) {
		return false
	}
	if !de.wuLastRefresh.IsZero() && now.Sub(de.wuLastRefresh) < 5*time.Second {
		return false
	}
	de.wuLastRefresh = now
	return true
}

// Called by the existing active-session heartbeat and send path. Discovery
// probes stay on the upstream scheduler. Refresh local NAT mappings as well
// and publish them after STUN, even when no cached UDP endpoint remains.
func (de *endpoint) wuRecoverLocked(now mono.Time) {
	if !de.wuRefreshDueLocked(now) {
		return
	}
	go de.c.wuRefresh(de)
}

func (c *Conn) wuRefresh(de *endpoint) {
	c.mu.Lock()
	if c.closed || c.privateKey.IsZero() {
		c.mu.Unlock()
		return
	}
	// Lock order: Conn before endpoint. Never schedule work for a removed peer.
	current, ok := c.peerMap.endpointForNodeKey(de.publicKey)
	if !ok || current != de {
		c.mu.Unlock()
		return
	}
	de.mu.Lock()
	addr := de.derpAddr
	de.mu.Unlock()
	if addr.IsValid() {
		if c.onEndpointRefreshed == nil {
			c.onEndpointRefreshed = make(map[*endpoint]func())
		}
		c.onEndpointRefreshed[de] = func() { c.enqueueCallMeMaybe(addr, de) }
	}
	c.mu.Unlock()
	c.ReSTUN("wudesk-path-recovery")
}
