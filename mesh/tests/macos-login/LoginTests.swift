import AppKit
import Foundation
import XCTest

final class LoginTests: XCTestCase {
    private func button(_ names: [String], in app: XCUIApplication) -> XCUIElement {
        let match = NSPredicate(format: "title IN %@ OR label IN %@ OR identifier IN %@", names, names, names)
        return app.buttons.matching(match).firstMatch
    }

    func testLoginButtonOpensDefaultBrowser() throws {
        continueAfterFailure = false
        let app = XCUIApplication(url: URL(fileURLWithPath: "/Applications/WuDesk.app"))
        let target = try XCTUnwrap(URL(string: "https://login.tailscale.com"))
        let defaultBrowser = try XCTUnwrap(NSWorkspace.shared.urlForApplication(toOpen: target))
        let browserID = try XCTUnwrap(Bundle(url: defaultBrowser)?.bundleIdentifier)
        let browser = XCUIApplication(bundleIdentifier: browserID)
        // Finish first launch before testing whether the app raises the browser.
        browser.launch()
        app.launch()
        // WuDesk exposes the workbench to accessibility before the two
        // first-launch dialogs finish appearing. Dismiss each in order.
        let later = button(["稍后", "稍後", "Later"], in: app)
        if later.waitForExistence(timeout: 20) { later.click() }
        let close = button(["关闭", "關閉", "Close"], in: app)
        if close.waitForExistence(timeout: 10) { close.click() }
        let devices = button(["Tailscale 设备", "Tailscale 設備"], in: app)
        XCTAssertTrue(devices.waitForExistence(timeout: 10))
        devices.click()
        let login = button(["连接 Tailscale", "連接 Tailscale"], in: app)
        XCTAssertTrue(login.waitForExistence(timeout: 20), "Login button did not appear")
        login.click()
        XCTAssertTrue(browser.wait(for: .runningForeground, timeout: 30), "Default browser did not come to foreground")

        // Read only the address on this disposable test VM. Never log the auth URL.
        let board = NSPasteboard.general
        defer { board.clearContents() }
        var verified = false
        for _ in 0..<12 {
            board.clearContents()
            browser.typeKey("l", modifierFlags: .command)
            browser.typeKey("c", modifierFlags: .command)
            Thread.sleep(forTimeInterval: 0.5)
            let url = URL(string: board.string(forType: .string) ?? "")
            if url?.scheme == "https", let host = url?.host,
               ["login.tailscale.com", "console.tailscale.com"].contains(host),
               browser.windows.firstMatch.title.lowercased().contains("tailscale") {
                verified = true
                break
            }
        }
        XCTAssertTrue(verified, "Browser did not navigate to the Tailscale HTTPS login origin")
    }
}
