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
        let peer = button("CI-peer")
        let refresh = app.buttons.matching(NSPredicate(format: "title == %@ OR label == %@", "刷新", "刷新")).firstMatch
        XCTAssertTrue(peer.waitForExistence(timeout: 10), "New online peer missing without manual refresh")
        XCTAssertTrue(peer.isEnabled)
        refresh.click()
        XCTAssertTrue(peer.wait(for: \.isEnabled, toEqual: false, timeout: 10))
        XCTAssertTrue(peer.exists, "Offline peer should remain visible")
        refresh.click()
        XCTAssertTrue(peer.wait(for: \.isEnabled, toEqual: true, timeout: 10))
        peer.click()
        let endpoint = NSPredicate(format: "value == %@", "100.64.1.2")
        XCTAssertTrue(app.textFields.matching(endpoint).firstMatch.waitForExistence(timeout: 8))
    }
}
