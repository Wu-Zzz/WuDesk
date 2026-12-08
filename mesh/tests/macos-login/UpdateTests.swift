import Foundation
import XCTest

final class UpdateTests: XCTestCase {
    func testDownload() throws {
        continueAfterFailure = false
        let app = XCUIApplication(bundleIdentifier: "io.github.wu-zzz.wudesk")
        app.launch()
        let later = app.buttons.matching(NSPredicate(format: "title == %@ OR label == %@", "稍后", "稍后")).firstMatch
        if later.waitForExistence(timeout: 20) { later.click() }
        let install = app.buttons.matching(NSPredicate(format: "title == %@ OR label == %@", "安装更新", "安装更新")).firstMatch
        XCTAssertTrue(install.waitForExistence(timeout: 30))
        install.click()
        // The confirmation intentionally focuses Cancel by default.
        let cancel = app.buttons.matching(NSPredicate(format: "title == %@ OR label == %@", "取消", "取消")).firstMatch
        XCTAssertTrue(cancel.waitForExistence(timeout: 5))
        app.typeKey(.tab, modifierFlags: [])
        app.typeKey(.return, modifierFlags: [])
        // Stop before authorizing macOS. The relocated helper is copied
        // only after the signed package's length and digest are verified.
        let tmp = URL(fileURLWithPath: "/tmp")
        for _ in 0..<180 {
            let jobs = try FileManager.default.contentsOfDirectory(at: tmp, includingPropertiesForKeys: nil)
            for job in jobs where job.lastPathComponent.hasPrefix("crossdesk-update-") {
                let helper = job.appendingPathComponent("crossdesk_updater")
                let pkg = job.appendingPathComponent("WuDesk-macOS-arm64.pkg")
                if FileManager.default.isExecutableFile(atPath: helper.path),
                   FileManager.default.fileExists(atPath: pkg.path) { return }
            }
            Thread.sleep(forTimeInterval: 1)
        }
        XCTFail("Signed download did not reach the authorization stage")
    }
}
