import AppKit
import Vision
import XCTest

final class LoginTests: XCTestCase {
    private func clickText(_ markers: [String], in app: XCUIApplication) throws -> Bool {
        for button in app.buttons.allElementsBoundByIndex {
            let label = button.label.lowercased().replacingOccurrences(of: " ", with: "")
            if markers.contains(label) && button.isHittable {
                button.click()
                return true
            }
        }
        let image = app.screenshot().image
        var rect = CGRect(origin: .zero, size: image.size)
        let cg = try XCTUnwrap(image.cgImage(forProposedRect: &rect, context: nil, hints: nil))
        let request = VNRecognizeTextRequest()
        // The newer OCR revision requires a Neural Engine unavailable in hosted VMs.
        request.revision = VNRecognizeTextRequestRevision2
        request.usesCPUOnly = true
        request.recognitionLanguages = ["zh-Hans", "en-US"]
        try VNImageRequestHandler(cgImage: cg).perform([request])
        for word in request.results ?? [] {
            let text = word.topCandidates(1).first?.string.lowercased()
                .replacingOccurrences(of: " ", with: "") ?? ""
            guard markers.contains(text) else { continue }
            let box = word.boundingBox
            app.coordinate(withNormalizedOffset: CGVector(dx: box.midX, dy: 1 - box.midY)).click()
            return true
        }
        return false
    }

    func testLoginButtonOpensDefaultBrowser() throws {
        continueAfterFailure = false
        let app = XCUIApplication(bundleIdentifier: "cn.crossdesk.app")
        let target = try XCTUnwrap(URL(string: "https://login.tailscale.com"))
        let defaultBrowser = try XCTUnwrap(NSWorkspace.shared.urlForApplication(toOpen: target))
        let browserID = try XCTUnwrap(Bundle(url: defaultBrowser)?.bundleIdentifier)
        let browser = XCUIApplication(bundleIdentifier: browserID)
        // Finish first launch before testing whether the app raises the browser.
        browser.launch()
        app.launch()
        var opened = false
        for _ in 0..<20 {
            if try clickText(["tailscale设备", "tailscale設備"], in: app) { opened = true; break }
            if try !clickText(["later", "稍后", "以后", "知道了", "gotit", "关闭", "close", "ok"], in: app) {
                app.typeKey(.escape, modifierFlags: [])
            }
            Thread.sleep(forTimeInterval: 0.7)
        }
        XCTAssertTrue(opened, "Tailscale device panel did not open")
        var clicked = false
        for _ in 0..<12 {
            if try clickText(["连接tailscale", "連接tailscale"], in: app) { clicked = true; break }
            Thread.sleep(forTimeInterval: 0.75)
        }
        XCTAssertTrue(clicked, "Login button did not appear")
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
            if url?.scheme == "https" && url?.host == "login.tailscale.com" { verified = true; break }
        }
        XCTAssertTrue(verified, "Browser did not navigate to the Tailscale HTTPS login origin")
    }
}
