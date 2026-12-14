package magicsock

import (
	"bytes"
	"crypto/sha256"
	"fmt"
	"github.com/tailscale/wireguard-go/tun/tuntest"
	"iter"
	"net"
	"net/netip"
	"slices"
	"testing"
	"time"

	"tailscale.com/tailcfg"
	"tailscale.com/tstime/mono"
	"tailscale.com/types/key"
)

func TestWuDeskNoDERPPayload(t *testing.T) {
	c := &Conn{logf: t.Logf}
	buf := []byte{4, 0, 0, 0, 1, 2, 3, 4}
	k := key.NewNode().Public()
	if ok, err := c.SendDERPPacketTo(k, 20, buf); ok || err != nil {
		t.Fatal("DERP data must be dropped before creating a write channel")
	}
	dm := derpReadResult{regionID: 20, src: k, n: len(buf), copyBuf: func(b []byte) int { return copy(b, buf) }}
	c.onDERPRecv = func(tailcfg.DERPRegionID, key.NodePublic, []byte) bool {
		t.Fatal("payload reached receive handler")
		return false
	}
	if n, ep := c.processDERPReadResult(dm, make([]byte, 128)); n != 0 || ep != nil {
		t.Fatal("DERP payload reached WireGuard")
	}
}

func TestWuDeskRelayIdentity(t *testing.T) {
	pin := fmt.Sprintf("%x", sha256.Sum256([]byte("stable-host")))
	if !wuPinnedRelay("stable-host", pin) || wuPinnedRelay("same-name", pin) || wuPinnedRelay("", pin) || wuPinnedRelay("stable-host", "") {
		t.Fatal("relay pin mismatch")
	}
	c := &Conn{logf: t.Logf}
	ep := &endpoint{c: c}
	r := &c.relayManager
	a := epAddr{ap: netip.MustParseAddrPort("192.0.2.4:40000")}
	if !c.wuPathAllowed(a) {
		t.Fatal("direct path rejected")
	}
	a.vni.Set(19)
	k := key.NewNode().Public()
	bad := key.NewNode().Public()
	r.wuAllowed.Store(&k)
	if c.wuPathAllowed(a) {
		t.Fatal("unverified incoming relay")
	}
	ep.setBestAddrLocked(addrQuality{epAddr: a, wuRelay: bad})
	if c.wuPathAllowed(a) {
		t.Fatal("wrong relay accepted")
	}
	ep.setBestAddrLocked(addrQuality{epAddr: a, wuRelay: k})
	if !c.wuPathAllowed(a) {
		t.Fatal("approved path missing")
	}
	r.wuAllowed.Store(nil)
	if c.wuPathAllowed(a) {
		t.Fatal("revoked path still allowed")
	}
	r.wuAllowed.Store(&k)
	ep.clearBestAddrLocked()
	if c.wuPathAllowed(a) {
		t.Fatal("reset left a stale mapping")
	}
}

func TestWuDeskPathRefresh(t *testing.T) {
	now := mono.Now()
	de := &endpoint{c: &Conn{}}
	de.disco.Store(&endpointDisco{})
	de.bestAddr.ap = netip.MustParseAddrPort("192.0.2.1:41641")
	de.trustBestAddrUntil = now.Add(time.Second)
	if de.wuRefreshDueLocked(now) {
		t.Fatal("healthy direct session was reprobed")
	}
	if !de.wuRefreshDueLocked(now.Add(2*time.Second)) || de.wuRefreshDueLocked(now.Add(3*time.Second)) ||
		!de.wuRefreshDueLocked(now.Add(7*time.Second)) {
		t.Fatal("retry timing")
	}
}

// Force both UDP ports to change on an already established pair. No explicit
// restun call here: the active transport must publish the new addresses itself.
func TestWuDeskRePunch(t *testing.T) {
	ln := localhostListener{}
	dm, cleanup := runDERPAndStun(t, t.Logf, ln, netip.MustParseAddr("127.0.0.1"))
	defer cleanup()
	a := newMagicStack(t, t.Logf, ln, dm)
	defer a.Close()
	b := newMagicStack(t, t.Logf, ln, dm)
	defer b.Close()
	stop := meshStacks(t.Logf, nil, a, b)
	defer stop()
	exchange := func() {
		t.Helper()
		pkt := tuntest.Ping(b.IP(), a.IP())
		deadline := time.After(17 * time.Second)
		for {
			select {
			case a.tun.Outbound <- pkt:
			case <-deadline:
				t.Fatal("sender stalled")
			}
			select {
			case data := <-b.tun.Inbound:
				if !bytes.Equal(data, pkt) {
					t.Fatal("unexpected packet")
				}
				return
			case <-time.After(250 * time.Millisecond):
			case <-deadline:
				t.Fatal("no delivery over recovered path")
			}
		}
	}
	exchange()
	mustDirect(t, t.Logf, a, b)
	for _, s := range []*magicStack{a, b} {
		old := s.conn.LocalPort()
		if err := s.conn.rebind(dropCurrentPort); err != nil {
			t.Fatal(err)
		}
		if s.conn.LocalPort() == old {
			t.Fatal("UDP port did not rotate")
		}
		s.conn.resetEndpointStates()
	}
	exchange()
	mustDirect(t, t.Logf, a, b)
	mustDirect(t, t.Logf, b, a)
	for _, s := range []*magicStack{a, b} {
		if s.conn.metrics.inboundPacketsDERPTotal.Value() != 0 || s.conn.metrics.outboundPacketsDERPTotal.Value() != 0 {
			t.Fatal("data reached DERP")
		}
	}
}

// No peer list, explicit ping or second outbound packet. A dropped first
// initiation would have to wait for WireGuard's five-second retransmission.
func TestWuDeskColdHandshake(t *testing.T) {
	testFirstHandshake(t, "cold")
}

func TestWuDeskStaleHandshake(t *testing.T) {
	testFirstHandshake(t, "stale")
}

func TestWuDeskLateAddressHandshake(t *testing.T) {
	testFirstHandshake(t, "late")
}

func TestWuDeskLostProbeHandshake(t *testing.T) {
	testFirstHandshake(t, "lost")
}

type wuTestAddresses []netip.AddrPort

func (a wuTestAddresses) All() iter.Seq2[int, netip.AddrPort] { return slices.All(a) }

func testFirstHandshake(t *testing.T, scenario string) {
	ln := localhostListener{}
	dm, cleanup := runDERPAndStun(t, t.Logf, ln, netip.MustParseAddr("127.0.0.1"))
	defer cleanup()
	a := newMagicStack(t, t.Logf, ln, dm)
	defer a.Close()
	b := newMagicStack(t, t.Logf, ln, dm)
	defer b.Close()
	stop := meshStacks(t.Logf, nil, a, b)
	defer stop()
	var ep *endpoint
	if scenario != "cold" {
		until := time.Now().Add(3 * time.Second)
		for {
			a.conn.mu.Lock()
			ep, _ = a.conn.peerMap.endpointForNodeKey(b.Public())
			a.conn.mu.Unlock()
			if ep != nil {
				ep.mu.Lock()
				if len(ep.endpointState) > 0 {
					break
				}
				ep.mu.Unlock()
			}
			if time.Now().After(until) {
				t.Fatal("peer not ready")
			}
			time.Sleep(10 * time.Millisecond)
		}
		switch scenario {
		case "stale":
			// The old mapping accepts UDP but no peer answers there.
			sink, err := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
			if err != nil {
				ep.mu.Unlock()
				t.Fatal(err)
			}
			defer sink.Close()
			ep.bestAddr.epAddr = epAddr{ap: sink.LocalAddr().(*net.UDPAddr).AddrPort()}
			ep.trustBestAddrUntil = mono.Now().Add(-time.Second)
		case "lost":
			// A probe has just left, with no reply. The upstream rate
			// limiter suppresses an immediate new ping from send().
			for _, st := range ep.endpointState {
				st.lastPing = mono.Now()
			}
		case "late":
			clear(ep.endpointState)
		}
		ep.mu.Unlock()
	}
	pkt := tuntest.Ping(b.IP(), a.IP())
	deadline := time.After(3 * time.Second)
	select {
	case a.tun.Outbound <- pkt:
	case <-deadline:
		t.Fatal("sender stalled")
	}
	if scenario == "late" {
		delayed := netip.AddrPortFrom(netip.MustParseAddr("127.0.0.1"), b.conn.LocalPort())
		time.Sleep(100 * time.Millisecond)
		ep.mu.Lock()
		ep.setEndpointsLocked(wuTestAddresses{delayed})
		ep.mu.Unlock()
	}
	select {
	case got := <-b.tun.Inbound:
		if !bytes.Equal(got, pkt) {
			t.Fatal("unexpected packet")
		}
	case <-deadline:
		t.Fatal("first handshake missed discovery")
	}
	for _, s := range []*magicStack{a, b} {
		if s.conn.metrics.inboundPacketsDERPTotal.Value() != 0 || s.conn.metrics.outboundPacketsDERPTotal.Value() != 0 {
			t.Fatal("WireGuard traffic reached DERP")
		}
	}
}

func TestWuDeskHandshakeLifetime(t *testing.T) {
	de := &endpoint{c: &Conn{}}
	de.disco.Store(&endpointDisco{})
	de.mu.Lock()
	defer de.mu.Unlock()
	defer de.wuCancelHandshakeLocked()
	hold := func(buf ...[]byte) bool { return de.wuHoldHandshakeLocked(7, buf, 8) }
	pkt := make([]byte, 8+148)
	pkt[8] = 4
	if hold(pkt) || hold(pkt[:8]) || hold() {
		t.Fatal("queued data or empty packet")
	}
	pkt[8] = 1
	if hold(pkt, pkt) || hold(pkt[:len(pkt)-1]) || !hold(pkt) {
		t.Fatal("initiation filter")
	}
	pkt[8] = 0
	h := de.wuPending
	if h.packet[8] != 1 || h.flow != 7 || h.offset != 8 {
		t.Fatal("buffer reuse or lost flow")
	}
	reply := make([]byte, 8+92)
	reply[8] = 2
	if !hold(reply) || de.wuPending == h {
		t.Fatal("stale handshake retained")
	}
	de.resetLocked()
	if de.wuPending != nil {
		t.Fatal("pending handshake survived reset")
	}
	if !hold(reply) {
		t.Fatal("reply not held")
	}
	de.mu.Unlock()
	time.Sleep(wuHandshakeLifetime + 150*time.Millisecond)
	de.mu.Lock()
	if de.wuPending != nil {
		t.Fatal("expired handshake retained")
	}
}
