import Foundation
import XCTest

final class PeerTests: XCTestCase {
    func testBundledPeerRefresh() throws {
        continueAfterFailure = false
        let app = XCUIApplication(url: URL(fileURLWithPath: "/Applications/WuDesk.app"))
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
        XCTAssertTrue(button("连接 Tailscale").waitForExistence(timeout: 10))
        let refresh = button("刷新")
        for phase in ["initial", "recent", "offline", "back"] {
            let peer = button("CI-peer-" + phase)
            XCTAssertTrue(peer.waitForExistence(timeout: 12), "No refresh at phase " + phase)
            XCTAssertTrue(peer.isEnabled, "An offline report must allow a direct retry")
            if phase == "back" { peer.click() } else { refresh.click() }
        }
        XCTAssertTrue(button("取消").waitForExistence(timeout: 8))
        button("取消").click()
        let endpoint = NSPredicate(format: "value == %@", "100.64.1.2:52888")
        XCTAssertTrue(app.textFields.matching(endpoint).firstMatch.waitForExistence(timeout: 8))
    }
}
