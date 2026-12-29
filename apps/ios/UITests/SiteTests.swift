// The phone app for the website and the film (site/tools/phone.sh records the screen meanwhile): its list, a computer's
// screen worked with fingers, upright and on its side, the keyboards, files and a shell. Against a platform and hosts of the
// lab's on this Mac, as AppTests; checks nothing itself. Where each scene begins goes to a file, by this Mac's clock.
import XCTest

final class SiteTests: XCTestCase {
    private let env = ProcessInfo.processInfo.environment
    private var app: XCUIApplication!
    private var zh: Bool { env["YREMOTE_WORDS"] == "zh" }

    private func any(_ id: String) -> XCUIElement { app.descendants(matching: .any)[id].firstMatch }
    private func wait(_ e: XCUIElement, _ s: TimeInterval = 20) { XCTAssertTrue(e.waitForExistence(timeout: s), "\(e)") }
    private func rest(_ s: Double) { Thread.sleep(forTimeInterval: s) }
    private func shot(_ name: String) {
        let a = XCTAttachment(screenshot: XCUIScreen.main.screenshot())
        a.name = name
        a.lifetime = .keepAlways
        add(a)
    }
    private func mark(_ name: String) {
        let line = String(format: "%@ %.3f\n", name, Date().timeIntervalSince1970)
        guard let f = fopen(env["YREMOTE_MARKS"]!, "a") else { return XCTFail("no marks") }
        fputs(line, f)
        fclose(f)
    }
    private func type(_ id: String, _ text: String) {
        let e = any(id)
        wait(e)
        e.tap()
        e.typeText(text)
    }
    private func middle(_ e: XCUIElement) -> CGPoint { CGPoint(x: e.frame.midX, y: e.frame.midY) }
    private func tool(_ name: String) {
        any("menu").tap()
        let b = any("panel").buttons[name]
        wait(b)
        b.tap()
    }

    /// The platform and the account; the two computers with a picture reached once, so that a tap goes to them.
    private func begin(_ which: [String]) {
        continueAfterFailure = false
        XCUIDevice.shared.orientation = .portrait
        app = XCUIApplication()
        app.launchArguments = ["-fresh", "1", "-fingers", env["YREMOTE_FLASH"]!, "-folder", env["YREMOTE_FOLDER"]!, "-pad-seen-2", "9", "-touch-direct", "0", "-board", "0", "-pointer-speed", "1.0",
                               "-AppleLanguages", zh ? "(zh-Hans)" : "(en)", "-AppleLocale", zh ? "zh_CN" : "en_US"]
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
        for w in which {
            wait(any("new"))
            any("new").tap()
            type("target", env["YREMOTE_\(w)"]!)
            type("secret", env["YREMOTE_\(w)_CODE"]!)
            type("password", env["YREMOTE_PASSWORD"]!)
            let keep = app.switches.firstMatch
            if !keep.isHittable { app.swipeUp() }
            keep.switches.firstMatch.tap()
            any("connect").tap()
            wait(any("menu"), 30)
            rest(2)
            leave()
        }
    }
    /// SCENES: only these, for one to be made again; none said: all.
    private func wants(_ s: String) -> Bool { (env["YREMOTE_SCENES"] ?? "").isEmpty || env["YREMOTE_SCENES"]!.contains(s) }
    private func ready(_ e: XCUIElement) {
        let x = XCTNSPredicateExpectation(predicate: NSPredicate(format: "hittable == true"), object: e)
        XCTAssertEqual(XCTWaiter.wait(for: [x], timeout: 20), .completed, "\(e)")
    }
    private func leave() {
        tool(zh ? "断开" : "Disconnect")
        let sure = app.staticTexts[zh ? "还有文件在传" : "Files are still moving"]     // (asked in a bubble: its button is the last of that name)
        if sure.waitForExistence(timeout: 1.5) {
            let b = app.buttons.matching(NSPredicate(format: "label == %@", zh ? "断开" : "Disconnect"))
            b.element(boundBy: b.count - 1).tap()
        }
        wait(any("new"))
        rest(1)
    }

    func testPhone() throws {
        let first = ["open", "pad", "files", "keys"].contains { wants($0) }, second = wants("wide") || wants("term")
        begin((second ? ["RENDER"] : []) + (first ? ["HOME"] : []))
        if first { home() }
        if second { render() }
    }

    private func home() {
        let c = any("computer-\(env["YREMOTE_HOME"]!)")
        ready(c)
        rest(2)
        shot("phone-home")

        // a tap, and its screen is there
        let h = Hand()
        h.tap(1.2, middle(c))
        mark("open")
        h.play()
        wait(any("menu"), 30)
        rest(3)

        if wants("pad") {
            // the pad under the picture: the pointer goes along; two fingers on the picture make it larger, one moves it
            let p = Hand()
            p.along(0.8, 2.5, [CGPoint(x: 130, y: 610), CGPoint(x: 210, y: 575), CGPoint(x: 280, y: 600), CGPoint(x: 260, y: 650)])
            p.pinch(2.9, 4.0, CGPoint(x: 200, y: 270), CGPoint(x: 190, y: 285), 90, 250)
            p.along(4.3, 5.3, [CGPoint(x: 290, y: 330), CGPoint(x: 200, y: 260), CGPoint(x: 120, y: 240)])
            mark("pad")
            p.play()
            rest(1.5)
            shot("phone-pad")
            Hand().also { $0.pinch(0, 0.9, CGPoint(x: 200, y: 260), CGPoint(x: 200, y: 260), 250, 60) }.play()
            rest(1)
        }

        if wants("files") {
            tool(zh ? "文件" : "Files")
            let film = any("entry-harbor-poster.png")
            wait(film)
            rest(1)
            mark("files")
            rest(0.6)
            Hand().also { $0.tap(0, middle(film)) }.play()
            let get = app.buttons[zh ? "下载到手机" : "Download"].firstMatch
            wait(get)
            rest(0.6)
            Hand().also { $0.tap(0, middle(get)) }.play()
            let sent = middle(any("transfers"))
            mark("load")
            rest(0.3)
            Hand().also { $0.tap(0, sent) }.play()
            rest(1.2)
            shot("phone-files")
            rest(5)
            app.navigationBars.buttons[zh ? "完成" : "Done"].firstMatch.tap()
            rest(1)
            any("close-tool").tap()
            wait(any("menu"))
        }

        if wants("keys") {
            // a computer's keyboard, and the shortcuts
            app.buttons[zh ? "键盘" : "Keyboard"].firstMatch.tap()
            let lesson = app.buttons[zh ? "继续" : "Continue"]
            if lesson.waitForExistence(timeout: 1.5) { lesson.tap() }     // (the system's own, once on a new simulator)
            any("board-2").tap()
            wait(any("pad-1a"))
            rest(1)
            let k = Hand()
            for (i, u) in ["e3", "16", "1a", "04", "07"].enumerated() { k.tap(0.6 + 0.36 * Double(i), middle(any("pad-\(u)"))) }
            k.tap(2.8, middle(any("board-1")))
            mark("keys")
            k.play()
            rest(1.2)
            shot("phone-keys")
            any("board-0").tap()
            any("key-hide").tap()
            rest(1)
        }
        leave()
    }

    private func render() {
        let c = any("computer-\(env["YREMOTE_RENDER"]!)")
        ready(c)
        c.tap()
        wait(any("menu"), 30)
        if wants("wide") {
            XCUIDevice.shared.orientation = .landscapeLeft
            rest(4)
            let w = Hand(turned: app.frame.height)
            w.along(0.8, 2.0, [CGPoint(x: 470, y: 230), CGPoint(x: 400, y: 260), CGPoint(x: 350, y: 215)])
            w.pinch(2.6, 3.8, CGPoint(x: 560, y: 190), CGPoint(x: 540, y: 200), 90, 300)
            w.pinch(5.2, 6.2, CGPoint(x: 500, y: 200), CGPoint(x: 500, y: 200), 300, 80)
            mark("wide")
            w.play()
            rest(2)
            shot("phone-desk")
            XCUIDevice.shared.orientation = .portrait
            rest(2)
        }
        if wants("term") {
            tool(zh ? "终端" : "Terminal")
            wait(any("term-switch"))
            rest(3)
            mark("term")
            rest(0.5)
            app.typeText("Scripts/render.sh")
            rest(0.3)
            app.typeText("\n")
            rest(6)
            shot("phone-term")
        }
    }

    func testTablet() throws {
        begin(["RENDER"])
        XCUIDevice.shared.orientation = .landscapeLeft
        rest(3)
        shot("tablet-home")
        any("computer-\(env["YREMOTE_RENDER"]!)").tap()
        any("enter").tap()
        wait(any("menu"), 30)
        rest(5)
        shot("tablet-desk")
    }
}
