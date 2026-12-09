// The Tailscale project's in-memory test control server. Loopback only.
package main

import (
	"log"
	"net/http"
	"testing"

	"tailscale.com/tstest/integration"
	"tailscale.com/tstest/integration/testcontrol"
)

func TestControl(t *testing.T) {
	control := &testcontrol.Server{
		ExplicitBaseURL: "http://127.0.0.1:17981",
		DERPMap:         integration.RunDERPAndSTUN(t, func(string, ...any) {}, "127.0.0.1"),
		Logf:            func(string, ...any) {},
	}
	log.Fatal(http.ListenAndServe("127.0.0.1:17981", control))
}
