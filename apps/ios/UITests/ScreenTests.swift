// The fingers, the buttons, a mouse and the keyboards on a real screen view, against the lab's host (tools/lab/phone-ui.sh
// runs them on a phone and on a tablet and looks at what the host was told). The gestures' own rules are tested in
// libyremote (tests/unit/test_touch.c).
import XCTest

final class ScreenTests: XCTestCase {
    private var app: XCUIApplication!
    private var screen: XCUIElement { any("screen") }
    private func any(_ id: String) -> XCUIElement { app.descendants(matching: .any)[id].firstMatch }
    private func at(_ x: Double, _ y: Double) -> XCUICoordinate { screen.coordinate(withNormalizedOffset: CGVector(dx: x, dy: y)) }
    private func shot(_ name: String) {
        let a = XCTAttachment(screenshot: XCUIScreen.main.screenshot())
        a.name = name
        a.lifetime = .keepAlways
        add(a)
    }
    private func launch(_ more: [String] = []) {
        let env = ProcessInfo.processInfo.environment
        app = XCUIApplication()
        app.launchArguments = ["-direct", env["YREMOTE_DIRECT"] ?? "127.0.0.1:7260", "-key", env["YREMOTE_KEY"] ?? "", "-seconds", "300", "-still", "1", "-AppleLanguages", "(en)", "-pad-seen-2", "0", "-touch-direct", "0", "-board", "0"] + more
        app.launch()
        XCTAssertTrue(any("menu").waitForExistence(timeout: 20))
        XCTAssertTrue(screen.waitForExistence(timeout: 10))
        sleep(1)
    }
    override func setUp() { continueAfterFailure = false; XCUIDevice.shared.orientation = .portrait }

    /// A phone held upright: the pad, its buttons, the bar, the keyboard; then the panel, only watching, and on its side.
    func testPhone() throws {
        launch()
        shot("tall")
        at(0.5, 0.65).press(forDuration: 0.01, thenDragTo: at(0.7, 0.7))     // the pointer, on the pad
        at(0.5, 0.65).tap()                                                 // a click
        sleep(1)
        screen.twoFingerTap()                                               // a right click
        sleep(1)
        any("mouse-middle").tap()
        any("mouse-left").press(forDuration: 0.6)
        // on the picture: a finger moves it, a tap clicks there, held first it drags; the pad put away, the same
        at(0.5, 0.3).press(forDuration: 0.01, thenDragTo: at(0.15, 0.3))
        sleep(1)
        shot("moved")
        at(0.5, 0.3).tap()
        sleep(1)
        at(0.4, 0.3).press(forDuration: 0.8, thenDragTo: at(0.6, 0.35))
        sleep(1)
        any("bar-pad").tap()
        sleep(1)
        XCTAssertFalse(any("mouse-left").exists)
        shot("no-pad")
        screen.pinch(withScale: 1.6, velocity: 2)
        sleep(1)
        shot("zoomed")
        at(0.5, 0.6).tap()
        any("bar-pad").tap()
        XCTAssertTrue(any("mouse-left").waitForExistence(timeout: 5))
        app.buttons["All windows"].tap()
        app.buttons["Keyboard"].tap()
        XCTAssertTrue(app.keyboards.firstMatch.waitForExistence(timeout: 5))
        if app.buttons["Continue"].waitForExistence(timeout: 2) { app.buttons["Continue"].tap() }     // (the system's own lesson, once on a new simulator)
        sleep(1)
        for k in ["h", "e", "l", "l", "o"] { app.keys[k].tap() }     // (typeText wants a field it can see: ours is not one)
        app.buttons["ctrl"].tap()
        app.keys["c"].tap()
        app.buttons["esc"].tap()
        shot("keyboard")
        any("board-1").tap()                                                 // the shortcuts
        XCTAssertTrue(any("shortcut-0").waitForExistence(timeout: 5))
        sleep(1)
        shot("shortcuts")
        any("shortcut-0").tap()
        any("board-2").tap()                                                 // a computer's keyboard: held, for one key, locked
        XCTAssertTrue(any("pad-1a").waitForExistence(timeout: 5))
        sleep(1)
        shot("keys")
        any("pad-1a").press(forDuration: 1.2)
        any("pad-e0").tap()
        any("pad-1b").tap()
        any("pad-1b").tap()
        any("pad-e1").doubleTap()
        sleep(1)
        shot("keys-shift")
        any("pad-1d").tap()
        any("pad-1d").tap()
        any("pad-e1").tap()
        any("pad-01").tap()
        shot("keys-more")
        any("pad-3e").tap()
        any("board-0").tap()
        XCTAssertTrue(app.keyboards.firstMatch.waitForExistence(timeout: 5))
        any("key-hide").tap()

        any("menu").tap()
        XCTAssertTrue(app.buttons["Disconnect"].waitForExistence(timeout: 5))
        sleep(1)
        shot("panel")
        app.buttons["View only"].tap()                                       // nothing from here on reaches the computer
        any("menu").tap()
        XCTAssertFalse(any("mouse-left").exists)
        at(0.5, 0.4).tap()
        at(0.5, 0.4).doubleTap()
        at(0.5, 0.4).press(forDuration: 0.01, thenDragTo: at(0.2, 0.4))
        sleep(1)
        shot("watching")
        any("menu").tap()
        app.buttons["View only"].tap()
        app.buttons["Rotate"].tap()
        sleep(2)
        XCTAssertGreaterThan(app.frame.width, app.frame.height)
        shot("wide")
        any("menu").tap()
        XCTAssertTrue(app.buttons["Keyboard"].waitForExistence(timeout: 5))
        sleep(1)
        shot("wide-panel")
        app.buttons["Keyboard"].tap()
        any("board-2").tap()
        XCTAssertTrue(any("pad-3c").waitForExistence(timeout: 5))
        sleep(1)
        shot("wide-keys")
        any("pad-3c").tap()
        any("board-1").tap()
        sleep(1)
        shot("wide-shortcuts")
        XCTAssertTrue(any("shortcut-19").isHittable)
        any("board-0").tap()
        sleep(1)
        shot("wide-typing")
        any("key-hide").tap()
        any("menu").tap()
        sleep(1)
        app.swipeUp(velocity: .slow)
        app.buttons["Rotate"].tap()
        sleep(2)
        XCTAssertLessThan(app.frame.width, app.frame.height)
        shot("tall-again")
    }

    /// A tablet with a mouse and a keyboard.
    func testTablet() throws {
        try XCTSkipUnless(XCUIDevice.shared.supportsPointerInteraction, "no mouse here")
        XCUIDevice.shared.orientation = .landscapeLeft
        launch(["-touch-direct", "1", "-typing", "0"])
        let room = XCUIApplication(bundleIdentifier: "com.apple.springboard").frame.width
        if app.frame.width < room * 0.9 { whole() }                          // (a run that failed left it narrow)
        XCTAssertGreaterThan(app.frame.width, room * 0.9)
        shot("tablet")
        at(0.4, 0.5).hover()
        at(0.5, 0.5).hover()
        sleep(1)
        shot("hover")
        at(0.5, 0.5).click()
        sleep(1)
        at(0.6, 0.5).rightClick()
        sleep(1)
        at(0.3, 0.4).click(forDuration: 0.7, thenDragTo: at(0.6, 0.6))      // (held longer than what a finger's right click takes)
        sleep(1)
        screen.scroll(byDeltaX: 0, deltaY: -120)
        sleep(1)
        app.typeKey("c", modifierFlags: .control)
        app.typeKey(.tab, modifierFlags: [])
        app.typeKey(.downArrow, modifierFlags: [])
        app.typeKey("w", modifierFlags: .command)
        app.typeKey("v", modifierFlags: .command)
        app.typeKey("a", modifierFlags: [])
        sleep(1)
        any("menu").tap()
        sleep(1)
        shot("tablet-panel")
        any("panel").buttons["Keyboard"].tap()
        any("board-2").tap()
        XCTAssertTrue(any("pad-3b").waitForExistence(timeout: 5))
        sleep(1)
        shot("tablet-keys")
        any("pad-3b").tap()
        any("key-hide").tap()
        any("menu").tap()
        sleep(1)
        app.switches.matching(NSPredicate(format: "label BEGINSWITH 'Type with'")).firstMatch.switches.firstMatch.tap()
        at(0.1, 0.3).click()                                                 // (beside the panel: it closes)
        sleep(1)
        XCTAssertFalse(any("panel").exists)
        app.typeKey("q", modifierFlags: [])                                 // now as text, by this device's input method
        app.typeKey("x", modifierFlags: .control)                           // a shortcut is still keys
        sleep(1)
        shot("typing")
        XCUIDevice.shared.orientation = .portrait
        sleep(2)
        shot("tablet-tall")
        app.terminate()
        launch(["-touch-direct", "1", "-typing", "0"])
        any("menu").tap()
        XCTAssertTrue(any("panel").buttons["Disconnect"].waitForExistence(timeout: 5))
        any("panel").buttons["Disconnect"].tap()
        let direct = ProcessInfo.processInfo.environment["YREMOTE_DIRECT"] ?? ""
        XCTAssertTrue(any("computer-\(direct)").waitForExistence(timeout: 10))
        XCTAssertTrue(any("enter").exists)                                   // (the list and the page side by side)
        // a narrow window (iPadOS 26 on: its corner dragged) is one column again, at the same computer's page
        let full = app.frame.width
        app.coordinate(withNormalizedOffset: CGVector(dx: 0.997, dy: 0.997)).press(forDuration: 0.2, thenDragTo: app.coordinate(withNormalizedOffset: CGVector(dx: 0.45, dy: 0.95)))
        sleep(2)
        try XCTSkipIf(app.frame.width > full - 50, "this system's windows are not dragged")
        shot("tablet-narrow")
        let page = any("enter").exists
        app.navigationBars.buttons.firstMatch.tap()
        let list = any("more-\(direct)").waitForExistence(timeout: 5)
        whole()
        shot("tablet-again")
        XCTAssertTrue(page && list)
        XCTAssertGreaterThan(app.frame.width, full * 0.9)
    }
    /// The window as large as the screen again: twice on its upper edge. (By its buttons' place, which the system knows: the
    /// app's own places begin at the window's corner.)
    private func whole() {
        let b = XCUIApplication(bundleIdentifier: "com.apple.springboard").buttons["window-controls:best.yai.yremote.ios"]
        guard b.waitForExistence(timeout: 5) else { return }
        b.coordinate(withNormalizedOffset: CGVector(dx: 1, dy: 0.5)).withOffset(CGVector(dx: 150, dy: -4)).doubleTap()
        sleep(2)
    }
}
