import AppKit
import Foundation
import XCTest

final class LoginTests: XCTestCase {
    private func clickText(_ markers: [String], in app: XCUIApplication) throws -> Bool {
        for button in app.buttons.allElementsBoundByIndex {
            let names = [button.title, button.label, button.identifier, button.value as? String ?? ""]
            if names.contains(where: { markers.contains($0.lowercased().replacingOccurrences(of: " ", with: "")) }) && button.isHittable {
                button.click()
                return true
            }
        }
        // Hosted VMs may not have the Neural Engine required by Vision OCR.
        let file = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString + ".png")
        let image = XCUIScreen.main.screenshot().image
        guard let data = image.tiffRepresentation,
              let bitmap = NSBitmapImageRep(data: data),
              let png = bitmap.representation(using: .png, properties: [:]) else { return false }
        try png.write(to: file)
        defer { try? FileManager.default.removeItem(at: file) }
        let task = Process()
        task.executableURL = URL(fileURLWithPath: "/opt/homebrew/bin/tesseract")
        task.arguments = [file.path, "stdout", "--tessdata-dir", "/tmp/mesh-ocr", "-l", "chi_sim+eng", "--psm", "11", "tsv"]
        let pipe = Pipe()
        task.standardOutput = pipe
        task.standardError = FileHandle.nullDevice
        try task.run()
        let bytes = pipe.fileHandleForReading.readDataToEndOfFile()
        task.waitUntilExit()
        XCTAssertEqual(task.terminationStatus, 0)
        var lines: [String: (String, CGRect)] = [:]
        for row in String(decoding: bytes, as: UTF8.self).split(separator: "\n") {
            let f = row.split(separator: "\t", omittingEmptySubsequences: false)
            guard f.count == 12 && f[0] == "5", let x = Int(f[6]), let y = Int(f[7]),
                  let w = Int(f[8]), let h = Int(f[9]) else { continue }
            let key = f[1...4].joined(separator: "-")
            let box = CGRect(x: x, y: y, width: w, height: h)
            let (text, region) = lines[key] ?? ("", CGRect.null)
            lines[key] = (text + String(f[11]).lowercased(), region.union(box))
        }
        for (_, (text, box)) in lines {
            let label = text.replacingOccurrences(of: " ", with: "")
            guard markers.contains(where: { label == $0 || ($0.contains("tailscale") && label.contains($0)) }) else { continue }
            let screen = CGDisplayBounds(CGMainDisplayID())
            let point = CGPoint(x: screen.minX + box.midX * screen.width / CGFloat(bitmap.pixelsWide),
                                y: screen.minY + box.midY * screen.height / CGFloat(bitmap.pixelsHigh))
            CGEvent(mouseEventSource: nil, mouseType: .leftMouseDown, mouseCursorPosition: point, mouseButton: .left)?.post(tap: .cghidEventTap)
            CGEvent(mouseEventSource: nil, mouseType: .leftMouseUp, mouseCursorPosition: point, mouseButton: .left)?.post(tap: .cghidEventTap)
            return true
        }
        return false
    }

    func testLoginButtonOpensDefaultBrowser() throws {
        continueAfterFailure = false
        let app = XCUIApplication(bundleIdentifier: "io.github.wu-zzz.wudesk")
        let target = try XCTUnwrap(URL(string: "https://login.tailscale.com"))
        let defaultBrowser = try XCTUnwrap(NSWorkspace.shared.urlForApplication(toOpen: target))
        let browserID = try XCTUnwrap(Bundle(url: defaultBrowser)?.bundleIdentifier)
        let browser = XCUIApplication(bundleIdentifier: browserID)
        // Finish first launch before testing whether the app raises the browser.
        browser.launch()
        app.launch()
        Thread.sleep(forTimeInterval: 3)
        var opened = false
        for _ in 0..<5 {
            if try clickText(["later", "稍后", "稍後", "以后", "知道了", "gotit", "ok", "确定"], in: app) {
                Thread.sleep(forTimeInterval: 0.7)
                continue
            }
            if try clickText(["tailscale设备", "tailscale設備"], in: app) { opened = true; break }
            app.typeKey(.escape, modifierFlags: [])
            Thread.sleep(forTimeInterval: 0.7)
        }
        // Some hosted desktops return blank screenshots and no Slint AX children.
        // In that case click relative to the native WuDesk window, in points.
        let window = app.windows["WuDesk"].firstMatch
        if !opened {
            XCTAssertTrue(window.waitForExistence(timeout: 5))
            XCTAssertEqual(app.state, .runningForeground)
            let size = window.frame.size
            XCTAssertGreaterThanOrEqual(size.width, 640)
            XCTAssertGreaterThanOrEqual(size.height, 472)
            window.coordinate(withNormalizedOffset: CGVector(dx: 1, dy: 1))
                .withOffset(CGVector(dx: -92, dy: -361)).click()
        }
        var clicked = false
        for _ in 0..<5 {
            if try clickText(["连接tailscale", "連接tailscale"], in: app) { clicked = true; break }
            Thread.sleep(forTimeInterval: 0.75)
        }
        if !clicked {
            XCTAssertTrue(window.exists)
            XCTAssertEqual(app.state, .runningForeground)
            window.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 1))
                .withOffset(CGVector(dx: 0, dy: -347)).click()
        }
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
