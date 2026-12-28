// The app from its first page to a computer's files and shell, against a platform and hosts on this Mac
// (tools/lab/phone-app.sh runs them and looks at what they were told). Nothing of the person's: a data folder of its own,
// the computer's folder a temporary one.
import XCTest

final class AppTests: XCTestCase {
    private let env = ProcessInfo.processInfo.environment
    private var app: XCUIApplication!

    override func setUp() {
        continueAfterFailure = false
        app = XCUIApplication()
    }
    private func launch(_ more: [String] = []) {
        app.launchArguments = ["-fresh", "1", "-folder", env["YREMOTE_FOLDER"] ?? "/nonexistent", "-AppleLanguages", "(en)"] + more
        app.launch()
    }

    private func any(_ id: String) -> XCUIElement { app.descendants(matching: .any)[id].firstMatch }
    private func wait(_ e: XCUIElement, _ s: TimeInterval = 15) { XCTAssertTrue(e.waitForExistence(timeout: s), "\(e)") }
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
    private func usePlatform() {
        wait(any("settings"))
        any("settings").tap()
        type("platform-address", env["YREMOTE_PLATFORM"]!)
        any("platform-use").tap()
        wait(any("login-name"))
    }
    /// Its files or its terminals from the panel over the picture (the page behind has buttons of the same names).
    private func tool(_ name: String) {
        any("menu").tap()
        let b = any("panel").buttons[name]
        wait(b)
        b.tap()
    }

    /// The platform, the account and its computer on the first page; then another by its number, with the code and the
    /// access password; its picture, a file from it, a shell on it; and it is among the recent ones afterwards.
    func testFromTheFirstPage() throws {
        launch()
        shot("empty")
        usePlatform()
        type("login-name", "lab")
        type("login-password", env["YREMOTE_LOGIN"]!)
        shot("settings")
        any("login").tap()
        wait(any("account"))
        any("done").tap()
        wait(any("computer-\(env["YREMOTE_OTHER"]!)"), 40)
        wait(app.staticTexts["Online"].firstMatch)
        shot("home")

        any("new").tap()
        type("target", env["YREMOTE_NUMBER"]!)
        type("secret", env["YREMOTE_CODE"]!)
        type("password", "wrong password")
        shot("connect")
        any("connect").tap()
        type("ask-password", env["YREMOTE_PASSWORD"]!)       // (the wrong one is said, and asked for again)
        shot("password")
        any("again").tap()
        wait(any("menu"), 20)
        sleep(3)
        shot("picture")

        tool("Files")
        wait(any("entry-hello.txt"), 20)
        shot("files")
        any("folder-menu").tap()
        app.buttons["New folder"].tap()
        app.textFields["Name"].typeText("made on the phone")
        app.buttons["OK"].tap()
        wait(any("entry-made on the phone"))
        any("entry-hello.txt").tap()
        wait(app.buttons["Download"].firstMatch)
        app.buttons["Download"].firstMatch.tap()
        any("transfers").tap()
        XCTAssertTrue(app.staticTexts.containing(NSPredicate(format: "label BEGINSWITH 'Done'")).firstMatch.waitForExistence(timeout: 15))
        shot("transfers")
        app.navigationBars["Transfers"].buttons["Done"].tap()
        any("folder-menu").tap()
        app.buttons["From Files"].tap()              // (the system's own picker, at the app's folder or where it was last)
        let picked = app.cells.containing(NSPredicate(format: "label CONTAINS 'from-phone'")).firstMatch
        if !picked.waitForExistence(timeout: 4) {
            let here = app.cells.containing(NSPredicate(format: "label CONTAINS 'On My iPad'")).firstMatch
            if here.exists { here.tap(); app.cells.containing(NSPredicate(format: "label BEGINSWITH 'YRemote'")).firstMatch.tap() } else { app.buttons["Browse"].firstMatch.tap() }
            shot("picker")
        }
        wait(picked)
        picked.tap()
        app.buttons["Open"].firstMatch.tap()
        wait(any("entry-from-phone.txt"))
        any("close-tool").tap()

        wait(any("menu"))
        tool("Terminal")
        wait(any("term-switch"))
        sleep(3)
        app.typeText("echo from-the-phone > \"\(env["YREMOTE_PROOF"]!)\"\n")
        sleep(1)
        shot("terminal")
        any("close-tool").tap()

        wait(any("menu"))
        tool("Disconnect")
        wait(any("computer-\(env["YREMOTE_NUMBER"]!)"))
        shot("home-after")
        let wide = app.frame.width > 700                            // (the list and the page side by side)
        any("\(wide ? "computer" : "more")-\(env["YREMOTE_NUMBER"]!)").tap()
        wait(any("enter"))
        sleep(1)
        shot("computer")
        app.buttons["View only"].tap()                              // (paired: no code; the password was not kept: asked)
        type("ask-password", env["YREMOTE_PASSWORD"]!)
        any("again").tap()
        wait(any("menu"), 20)
        sleep(1)
        XCTAssertFalse(app.buttons["Keyboard"].exists)
        shot("view-only")
        tool("Disconnect")
        wait(any("enter"))
        if !wide { app.navigationBars.buttons.firstMatch.tap() }
        any("computer-\(env["YREMOTE_NUMBER"]!)").tap()              // a phone: a tap goes there at once
        if wide { any("enter").tap() }
        wait(any("ask-password"), 20)
        any("back").tap()
    }

    /// A link to a computer on a platform the phone does not have: asked first; none answers at the address: said.
    func testLink() throws {
        launch()
        app.open(URL(string: "yremote://connect?n=\(env["YREMOTE_NUMBER"]!)&c=abcd2345&p=0123456789abcdef&a=127.0.0.1:9")!)
        wait(app.alerts.firstMatch)
        shot("link")
        app.alerts.buttons["Connect"].tap()
        wait(app.alerts.buttons["Use"])
        shot("platform-ask")
        app.alerts.buttons["Use"].tap()
        let said = app.alerts.staticTexts.containing(NSPredicate(format: "label BEGINSWITH 'Cannot reach it'")).firstMatch
        wait(said, 25)
    }

    /// A large file on its way and a shell with a program running, the app put away for longer than the system lets it run,
    /// and in front again (tools/lab/phone-away.sh compares the file and looks at what the shell wrote).
    func testAway() throws {
        launch(["-direct", env["YREMOTE_DIRECT"]!, "-key", env["YREMOTE_KEY"]!, "-password", env["YREMOTE_PASSWORD"]!, "-still", "1", "-seconds", "600"])
        let file = env["YREMOTE_FILE"]!, proof = env["YREMOTE_PROOF"]!
        wait(any("menu"))
        sleep(2)
        tool("Files")
        wait(any("entry-\(file)"), 20)
        any("entry-\(file)").tap()
        wait(app.buttons["Download"].firstMatch)
        app.buttons["Download"].firstMatch.tap()
        any("close-tool").tap()
        wait(any("menu"))
        tool("Terminal")
        wait(any("term-switch"))
        sleep(2)
        app.typeText("kept=same; for i in $(seq 1 45); do echo tick $i; sleep 1; done; echo ran > \"\(proof)\"\n")
        sleep(1)
        shot("before")
        XCUIDevice.shared.press(.home)
        sleep(UInt32(env["YREMOTE_AWAY"] ?? "") ?? 45)
        app.activate()
        wait(any("term-switch"))
        sleep(4)
        shot("after")
        app.typeText("echo $kept >> \"\(proof)\"\n")
        any("close-tool").tap()
        wait(any("menu"))
        tool("Files")
        any("transfers").tap()
        shot("going")
        XCTAssertTrue(app.staticTexts.containing(NSPredicate(format: "label BEGINSWITH 'Done'")).firstMatch.waitForExistence(timeout: 150))
        shot("done")
    }
}
