import Foundation
import XCTest

final class PeerTests: XCTestCase {
    func testSystemPeerRefresh() throws {
        continueAfterFailure = false
        let app = XCUIApplication(bundleIdentifier: "io.github.wu-zzz.wudesk")
        func button(_ title: String) -> XCUIElement {
            let predicate = NSPredicate(format: "title CONTAINS %@ OR label CONTAINS %@", title, title)
            return app.buttons.matching(predicate).firstMatch
        }
        app.launch()
        let later = button("稍后")
        if later.waitForExistence(timeout: 10) { later.click() }
        let devices = button("Tailscale 设备")
        XCTAssertTrue(devices.waitForExistence(timeout: 10))
        devices.click()
        XCTAssertTrue(button("刷新").waitForExistence(timeout: 5))
        XCTAssertTrue(button("打开 Tailscale").waitForExistence(timeout: 10))
        let state = URL(fileURLWithPath: "/tmp/wudesk-ci-peer-status.json")
        let peer = button("CI-peer")
        func setOnline(_ online: Bool) throws {
            let json = #"{"BackendState":"Running","Peer":{"a":{"HostName":"CI-peer","Online":\#(online),"TailscaleIPs":["100.64.1.2"]}}}"#
            try json.write(to: state, atomically: true, encoding: .utf8)
        }
        try setOnline(true)
        XCTAssertTrue(peer.waitForExistence(timeout: 10), "New online peer missing without manual refresh")
        try setOnline(false)
        button("刷新").click()
        XCTAssertTrue(peer.waitForNonExistence(timeout: 10))
        try setOnline(true)
        button("刷新").click()
        XCTAssertTrue(peer.waitForExistence(timeout: 10))
        peer.click()
        let endpoint = NSPredicate(format: "value == %@", "100.64.1.2")
        XCTAssertTrue(app.textFields.matching(endpoint).firstMatch.waitForExistence(timeout: 8))
    }
}
