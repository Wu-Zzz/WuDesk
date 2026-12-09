// The Tailscale project's in-memory test control server. Loopback only.
package main

import (
	"log"
	"net/http"
	"tailscale.com/tailcfg"
	"tailscale.com/tstest/integration/testcontrol"
)

func main() {
	control := &testcontrol.Server{
		ExplicitBaseURL: "http://127.0.0.1:17981",
		DERPMap:         &tailcfg.DERPMap{Regions: map[tailcfg.DERPRegionID]*tailcfg.DERPRegion{}},
		Logf:            func(string, ...any) {},
	}
	log.Fatal(http.ListenAndServe("127.0.0.1:17981", control))
}
