// The fingers and the keyboard on a real screen view, against the lab's host (tools/lab/phone-ui.sh runs both and looks at
// what the host was told). The gestures' own rules are tested in libyremote (tests/unit/test_touch.c).
import XCTest

final class ScreenTests: XCTestCase {
    func testFingersAndKeys() throws {
        let app = XCUIApplication()
        let env = ProcessInfo.processInfo.environment
        app.launchArguments = ["-direct", env["YREMOTE_DIRECT"] ?? "127.0.0.1:7260", "-key", env["YREMOTE_KEY"] ?? "", "-seconds", "120", "-still", "1", "-AppleLanguages", "(en)"]
        app.launch()
        let menu = app.descendants(matching: .any)["menu"].firstMatch
        XCTAssertTrue(menu.waitForExistence(timeout: 10))
        let screen = app.descendants(matching: .any)["screen"].firstMatch
        XCTAssertTrue(screen.waitForExistence(timeout: 10))
        sleep(2)
        let mid = screen.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5))
        mid.press(forDuration: 0.01, thenDragTo: screen.coordinate(withNormalizedOffset: CGVector(dx: 0.7, dy: 0.55)))   // the pointer
        mid.tap()                                                                                                      // a click
        sleep(1)
        screen.twoFingerTap()                                                                                          // a right click
        sleep(1)
        menu.tap()
        app.buttons["Keyboard"].tap()
        XCTAssertTrue(app.keyboards.firstMatch.waitForExistence(timeout: 5))
        sleep(1)
        for k in ["h", "e", "l", "l", "o"] { app.keys[k].tap() }     // (typeText wants a field it can see: ours is not one)
        app.buttons["ctrl"].tap()
        app.keys["c"].tap()
        app.buttons["esc"].tap()
        add(shot(app, "keyboard"))
        screen.pinch(withScale: 2.5, velocity: 2)
        sleep(1)
        add(shot(app, "zoomed"))
    }
    private func shot(_ app: XCUIApplication, _ name: String) -> XCTAttachment {
        let a = XCTAttachment(screenshot: app.screenshot())
        a.name = name
        a.lifetime = .keepAlways
        return a
    }
}
