// The website's pictures of the phone app (site/tools/phone.sh): its list, a computer's screen, a shell of it. Against a
// platform and hosts of the lab's on this Mac, as AppTests; looks at nothing itself.
import XCTest

final class SiteTests: XCTestCase {
    private let env = ProcessInfo.processInfo.environment
    private var app: XCUIApplication!

    private func any(_ id: String) -> XCUIElement { app.descendants(matching: .any)[id].firstMatch }
    private func wait(_ e: XCUIElement, _ s: TimeInterval = 20) { XCTAssertTrue(e.waitForExistence(timeout: s), "\(e)") }
    private func shot(_ name: String) {
        let a = XCTAttachment(screenshot: XCUIScreen.main.screenshot())
        a.name = name
        a.lifetime = .keepAlways
        add(a)
    }
    private func type(_ id: String, _ text: String) {
        let e = any(id)
        wait(e)
        e.tap()
        e.typeText(text)
    }

    func testPictures() throws {
        continueAfterFailure = false
        let zh = env["YREMOTE_WORDS"] == "zh"
        app = XCUIApplication()
        app.launchArguments = ["-fresh", "1", "-folder", "/nonexistent", "-AppleLanguages", zh ? "(zh-Hans)" : "(en)", "-AppleLocale", zh ? "zh_CN" : "en_US"]
        app.launch()
        wait(any("settings"))
        any("settings").tap()
        type("platform-address", env["YREMOTE_PLATFORM"]!)
        any("platform-use").tap()
        type("login-name", "lab")
        type("login-password", env["YREMOTE_LOGIN"]!)
        any("login").tap()
        wait(any("account"))
        any("done").tap()
        wait(any("new"))
        any("new").tap()
        type("target", env["YREMOTE_NUMBER"]!)
        type("secret", env["YREMOTE_CODE"]!)
        type("password", env["YREMOTE_PASSWORD"]!)
        any("connect").tap()
        wait(any("menu"), 30)
        XCUIDevice.shared.orientation = .landscapeLeft
        sleep(6)
        shot("phone-desk")
        XCUIDevice.shared.orientation = .portrait
        sleep(2)
        any("menu").tap()
        let term = app.buttons[zh ? "终端" : "Terminal"]
        wait(term)
        term.tap()
        wait(any("term-switch"))
        sleep(3)
        app.typeText("Scripts/render.sh\n")
        sleep(12)
        shot("phone-term")
        any("close-tool").tap()
        wait(any("menu"))
        any("menu").tap()
        let off = app.buttons[zh ? "断开" : "Disconnect"]
        wait(off)
        off.tap()
        wait(any("computer-\(env["YREMOTE_NUMBER"]!)"))
        sleep(4)
        shot("phone-home")
    }
}
