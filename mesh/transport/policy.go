// Compiled into WuDesk's bundled Tailscale transport.
package magicsock

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"time"

	"github.com/tailscale/wireguard-go/device"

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

// Discovery starts in endpoint.send. Keep at most one encrypted handshake
// per peer until its first usable UDP path arrives. Never retain data packets
// or block WireGuard's send workers. All pending state is protected by de.mu.
type wuHandshake struct {
	tried        epAddr
	packet       []byte
	flow, offset int
	timer        *time.Timer
}

const wuHandshakeLifetime = 2 * time.Second

func (de *endpoint) wuHoldHandshakeLocked(flow int, buffs [][]byte, offset int) bool {
	if !hasUDPTransport || de.isWireguardOnly || de.disco.Load() == nil ||
		len(buffs) != 1 || offset < 0 || offset >= len(buffs[0]) {
		return false
	}
	b := buffs[0][offset:]
	if !looksLikeInitiationMsg(b) && !(len(b) == device.MessageResponseSize && b[0] == device.MessageResponseType) {
		return false
	}
	de.wuCancelHandshakeLocked()
	// WireGuard reuses the original buffer after Send returns. Preserve the
	// headroom required for the peer relay's Geneve header.
	h := &wuHandshake{packet: bytes.Clone(buffs[0]), flow: flow, offset: offset}
	// A cached address past its trust interval may still work. Keep its
	// normal immediate send, but replay once if discovery picks a new path.
	if addr := de.bestAddr.epAddr; de.c.wuPathAllowed(addr) {
		h.tried = addr
	}
	de.wuPending = h
	// A peer may still be starting when the first discovery ping arrives.
	// Allow one more round only for this pending dial. No idle polling.
	time.AfterFunc(400*time.Millisecond, func() {
		de.mu.Lock()
		defer de.mu.Unlock()
		if de.wuPending != h || de.expired || de.c == nil || de.c.closing.Load() {
			return
		}
		now := mono.Now()
		for ap, st := range de.endpointState {
			if !st.shouldDeleteLocked() && (st.lastPing.IsZero() || now.Sub(st.lastPing) >= 250*time.Millisecond) {
				de.startDiscoPingLocked(epAddr{ap: ap}, now, pingDiscovery, 0, nil)
			}
		}
	})
	h.timer = time.AfterFunc(wuHandshakeLifetime, func() {
		de.mu.Lock()
		if de.wuPending == h {
			de.wuPending = nil
		}
		de.mu.Unlock()
	})
	return true
}

func (de *endpoint) wuCancelHandshakeLocked() {
	if h := de.wuPending; h != nil {
		h.timer.Stop()
		de.wuPending = nil
	}
}

func (de *endpoint) wuPathReadyLocked() {
	h := de.wuPending
	if h == nil || !de.c.wuPathAllowed(de.bestAddr.epAddr) || !h.timer.Stop() {
		return
	}
	// The pong handler can hold both Conn.mu and endpoint.mu. Do not write
	// under either lock. Recheck after reset, replacement or relay revocation.
	go func() {
		de.mu.Lock()
		if de.wuPending != h {
			de.mu.Unlock()
			return
		}
		de.wuPending = nil
		addr, expired := de.bestAddr.epAddr, de.expired
		de.mu.Unlock()
		if addr == h.tried || expired || de.c.closing.Load() || de.c.networkDown() {
			return
		}
		if err := de.wuSendUDP(h.flow, addr, [][]byte{h.packet}, h.offset); err != nil {
			de.c.metrics.outboundPacketsDroppedErrors.Add(1)
		}
	}()
}
