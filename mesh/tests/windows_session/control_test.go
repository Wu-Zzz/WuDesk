// The Tailscale project's in-memory test control server. Loopback only.
package main

import (
	"log"
	"net"
	"net/http"
	"os"
	"testing"

	"tailscale.com/tstest/integration"
	"tailscale.com/tstest/integration/testcontrol"
)

// The isolated VM can withhold new control connections without replacing
// the in-memory tailnet or its identities. Existing streams die on service restart.
type gatedListener struct{ net.Listener }

func (l gatedListener) Accept() (net.Conn, error) {
	for {
		c, err := l.Listener.Accept()
		if err != nil {
			return nil, err
		}
		if _, e := os.Stat("control.offline"); os.IsNotExist(e) {
			return c, nil
		}
		c.Close()
	}
}

func TestControl(t *testing.T) {
	control := &testcontrol.Server{
		ExplicitBaseURL: "http://127.0.0.1:17981",
		DERPMap:         integration.RunDERPAndSTUN(t, func(string, ...any) {}, "127.0.0.1"),
		Logf:            func(string, ...any) {},
	}
	ln, err := net.Listen("tcp", "127.0.0.1:17981")
	if err != nil {
		t.Fatal(err)
	}
	log.Fatal(http.Serve(gatedListener{ln}, control))
}
