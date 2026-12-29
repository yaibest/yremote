// The app from its first page to a computer's files and shell, against a platform and hosts on this Mac
// (tools/lab/android-app.sh runs them and looks at what they were told). Nothing of the person's: a data folder of its own,
// the computer's folder a temporary one.
package best.yai.yremote.uitest

import android.content.Intent
import android.content.res.Configuration
import android.net.Uri
import android.os.SystemClock
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.inputmethod.InputConnection
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import androidx.test.uiautomator.By
import androidx.test.uiautomator.BySelector
import androidx.test.uiautomator.StaleObjectException
import androidx.test.uiautomator.UiDevice
import androidx.test.uiautomator.UiObject2
import androidx.test.uiautomator.Until
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.util.Locale
import java.util.regex.Pattern

private const val APP = "best.yai.yremote"

@RunWith(AndroidJUnit4::class)
class AppTest {
    private val ins = InstrumentationRegistry.getInstrumentation()
    private val dev = UiDevice.getInstance(ins)
    private val env = InstrumentationRegistry.getArguments()
    private val shots = ins.context.externalMediaDirs[0]

    private fun arg(k: String): String = env.getString(k) ?: error("no argument $k")
    private fun wait(s: BySelector, seconds: Int = 15): UiObject2 = dev.wait(Until.findObject(s), seconds * 1000L) ?: run { shot("failed"); dev.dumpWindowHierarchy(File(shots, "failed.xml")); throw AssertionError("not there: $s") }
    private fun any(id: String, seconds: Int = 15) = wait(By.res(id), seconds)
    /** The app's own word (the names of res/values/words.xml), in the language the run has; up to what it puts in. */
    private val words by lazy {
        val c = Configuration(ins.context.resources.configuration).apply { setLocale(Locale.forLanguageTag(env.getString("lang") ?: "en-US")) }
        ins.context.createPackageContext(APP, 0).createConfigurationContext(c).resources
    }
    private fun say(name: String): String = words.getString(words.getIdentifier(name, "string", APP).also { check(it != 0) { "no word $name" } }).substringBefore("%1")
    private fun word(name: String, seconds: Int = 15) = wait(By.text(say(name)), seconds)
    /** A transfer's line when it is through: "Done · 1.07 GB" (the sheet's own button says only "Done"). */
    private fun through(seconds: Int = 15) = wait(By.text(Pattern.compile("${Pattern.quote(say("tk_done"))} · .*")), seconds)
    private fun starts(name: String, seconds: Int = 15) = wait(By.text(Pattern.compile("${Pattern.quote(say(name))}.*", Pattern.DOTALL)), seconds)
    /** (what is found may be made anew before it is touched: found again then) */
    private fun <T> on(s: BySelector, seconds: Int = 15, f: (UiObject2) -> T): T {
        repeat(4) { try { return f(wait(s, seconds)) } catch (_: StaleObjectException) { Thread.sleep(200) } }
        throw AssertionError("never still: $s")
    }
    private fun tap(id: String, seconds: Int = 15) = on(By.res(id), seconds) { it.click() }
    private fun tapWord(name: String) = on(By.text(say(name))) { it.click() }
    private fun type(id: String, t: String) = on(By.res(id)) { it.text = t }
    private fun shot(name: String) { Thread.sleep(400); dev.takeScreenshot(File(shots, "$name.png")) }
    private fun sleep(s: Int) = Thread.sleep(s * 1000L)
    /** Pressed as on a keyboard, to whatever has the focus. */
    private fun keys(t: String) { ins.sendStringSync(t) }

    private fun launch(vararg more: Pair<String, String>) {
        dev.executeShellCommand("am force-stop $APP")
        val i = Intent().setClassName(APP, "$APP.MainActivity").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK).putExtra("fresh", "1").putExtra("folder", env.getString("folder"))
        for ((k, v) in more) i.putExtra(k, v)
        ins.context.startActivity(i)
    }
    /** Its files or its terminals, or to end it, from the panel. */
    private fun tool(name: String) {
        tap("menu", 20)
        on(By.text(say(name)).hasAncestor(By.res("panel"))) { it.click() }
    }

    @Before fun awake() { dev.wakeUp(); dev.executeShellCommand("wm dismiss-keyguard") }

    /** The platform, the account and its computer on the first page; then another by its number, with the code and the
     *  access password; its picture, a file from it and to it, a shell on it; and it is among the recent ones afterwards. */
    @Test fun fromTheFirstPage() {
        launch()
        any("settings")
        shot("empty")
        tap("settings")
        type("platform-address", arg("platform"))
        tap("platform-use")
        type("login-name", "lab")
        type("login-password", arg("login"))
        shot("settings")
        tap("login")
        any("account")
        shot("account")
        tap("back")
        any("computer-${arg("other")}", 40)
        word("st_online")
        shot("home")

        tap("new")
        type("target", arg("number"))
        type("secret", arg("code"))
        type("password", "wrong password")
        shot("connect")
        tap("connect")
        type("ask-password", arg("password"))          // (the wrong one is said, and asked for again)
        shot("password")
        tap("again")
        any("menu", 20)
        sleep(3)
        shot("picture")
        tap("menu")
        any("panel")
        shot("menu")
        tapWord("keyboard")
        any("key-esc")
        sleep(1)
        shot("keyboard")
        tap("key-hide")

        tool("open_files")
        any("entry-hello.txt", 20)
        shot("files")
        tap("folder-menu")
        word("new_folder")
        shot("folder-menu")
        tapWord("new_folder")
        type("name", "made on the phone")
        tapWord("ok")
        any("entry-made on the phone")
        tap("entry-hello.txt")
        tapWord("download")
        tap("transfers")
        through()
        shot("transfers")
        tap("transfers-done")
        tap("folder-menu")
        tapWord("upload_files")                      // (the system's own page)
        val picked = By.text("from-phone.txt")
        if (dev.wait(Until.findObject(picked), 4000) == null) {
            shot("picker")
            on(By.desc("Show roots")) { it.click() }
            on(By.text("Downloads")) { it.click() }
        }
        on(picked) { it.click() }
        any("entry-from-phone.txt")
        tap("close-tool")

        tool("open_term")
        any("term-switch")
        sleep(3)
        keys("echo from-the-phone > \"${arg("proof")}\"\n")
        sleep(1)
        shot("terminal")
        tap("close-tool")

        tool("disconnect")
        any("computer-${arg("number")}")
        shot("home-after")
        val wide = dev.findObject(By.res("enter")) != null     // (its page beside the list: a tap shows it)
        fun go() { tap("computer-${arg("number")}"); if (wide) tap("enter") }
        if (!wide) {
            tap("more-${arg("number")}")
            any("enter")
            shot("computer")
            tap("back")
        }
        go()        // (paired: no code; the password was not kept: asked)
        type("ask-password", arg("password"))
        tapWord("remember")
        tap("again")
        repeat(2) {                             // (kept now: straight in the second time)
            tap("menu", 20)
            word("keyboard", 20)                // (only there once it may be controlled)
            on(By.res("disconnect")) { b -> b.click() }
            if (it == 0) go()
        }
        any("settings")
    }

    /** A link to a computer on a platform the phone does not have: asked first; none answers at the address: said. */
    @Test fun link() {
        launch()
        any("settings")
        ins.context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse("yremote://connect?n=${arg("number")}&c=abcd2345&p=0123456789abcdef&a=127.0.0.1:9")).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        starts("link_ask")
        shot("link")
        tapWord("connect")
        word("platform_use")
        shot("platform-ask")
        tapWord("platform_use")
        starts("pf_net", 25)
        shot("link-end")
    }

    /** A large file on its way and a shell with a program running, the app put away, and in front again
     *  (tools/lab/android-away.sh compares the file and looks at what the shell wrote). */
    @Test fun away() {
        launch("direct" to arg("direct"), "key" to arg("key"), "password" to arg("password"), "still" to "1", "seconds" to "600")
        sleep(2)
        tool("open_files")
        tap("entry-${arg("file")}", 20)
        tapWord("download")
        tap("close-tool")
        tool("open_term")
        any("term-switch")
        sleep(2)
        keys("kept=same; for i in \$(seq 1 45); do echo tick \$i; sleep 1; done; echo ran > \"${arg("proof")}\"\n")
        sleep(1)
        shot("before")
        dev.pressHome()
        sleep(arg("away").toInt())
        ins.context.startActivity(Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER).setClassName(APP, "$APP.MainActivity").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        any("term-switch")
        sleep(4)
        shot("after")
        keys("echo \$kept >> \"${arg("proof")}\"\n")
        tap("close-tool")
        tool("open_files")
        tap("transfers")
        shot("going")
        through(200)
        shot("done")
    }

    private fun direct() = launch("direct" to arg("direct"), "key" to arg("key"), "password" to arg("password"), "still" to "1", "seconds" to "600")

    /** The back key over the picture is the phone's: the panel, and it closes it. */
    @Test fun back() {
        direct()
        any("menu", 20)
        sleep(2)
        dev.pressKeyCode(KeyEvent.KEYCODE_BACK)
        any("panel")
        dev.pressKeyCode(KeyEvent.KEYCODE_BACK)
        check(dev.wait(Until.gone(By.res("panel")), 5000)) { "the panel stays" }
        dev.pressKeyCode(KeyEvent.KEYCODE_BACK)
        tap("disconnect")
        any("settings")
    }

    /** Fingers on the glass, all at once: down, a moment, up. */
    private fun touch(vararg at: Pair<Float, Float>) = fingers(at.toList(), listOf())

    /** The first of them down, then the others; along (each a move of the last one); up in the other order. */
    private fun fingers(at: List<Pair<Float, Float>>, along: List<Pair<Float, Float>>, rest: Long = 300) {
        val t = SystemClock.uptimeMillis()
        val quick = along.isEmpty()        // (a tap is as long as it is meant to be, however slowly this machine takes it)
        var step = 0L
        val now = at.toMutableList()
        fun send(action: Int, n: Int) {
            val p = Array(n) { MotionEvent.PointerProperties().apply { id = it; toolType = MotionEvent.TOOL_TYPE_FINGER } }
            val c = Array(n) { MotionEvent.PointerCoords().apply { x = now[it].first; y = now[it].second; pressure = 1f; size = 1f } }
            val e = MotionEvent.obtain(t, if (quick) t + 10 * step++ else SystemClock.uptimeMillis(), action, n, p, c, 0, 0, 1f, 1f, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0)
            ins.uiAutomation.injectInputEvent(e, true)
            e.recycle()
        }
        send(MotionEvent.ACTION_DOWN, 1)
        if (along.isNotEmpty()) Thread.sleep(rest)
        for (i in 1 until at.size) send(MotionEvent.ACTION_POINTER_DOWN or (i shl MotionEvent.ACTION_POINTER_INDEX_SHIFT), i + 1)
        for (m in along) { now[now.size - 1] = m; send(MotionEvent.ACTION_MOVE, now.size); Thread.sleep(16) }
        Thread.sleep(40)
        for (i in at.size - 1 downTo 1) send(MotionEvent.ACTION_POINTER_UP or (i shl MotionEvent.ACTION_POINTER_INDEX_SHIFT), i + 1)
        send(MotionEvent.ACTION_UP, 1)
    }
    /** One finger, resting first. */
    private fun slid(along: List<Pair<Float, Float>>, rest: Long) = fingers(listOf(along[0]), along, rest)
    /** A key of the drawn keyboard, by its usage. */
    private fun press(key: String, times: Int = 1, ms: Long = 0) {
        val at = on(By.res("pad-$key")) { middle(it) }
        repeat(times) { if (ms > 0) slid(listOf(at), ms) else touch(at); Thread.sleep(80) }
    }
    private fun middle(o: UiObject2) = o.visibleCenter.let { it.x.toFloat() to it.y.toFloat() }

    /** A phone held upright: the pad below the picture, its buttons (one held while another finger moves), only watching, turned
     *  on its side; the keyboard: letters, a word composed, the bar's keys; a real keyboard's. */
    @Test fun fingersAndKeys() {
        dev.executeShellCommand("ime enable ${TestKeyboard.ID}")
        dev.executeShellCommand("ime set ${TestKeyboard.ID}")
        try {
            direct()
            any("menu", 20)
            sleep(2)
            shot("tall")
            val w = dev.displayWidth
            val h = dev.displayHeight
            val y = h * 0.7f
            dev.swipe(w / 2, y.toInt(), w * 7 / 10, (h * 0.74f).toInt(), 20)
            sleep(1)
            touch(w / 2f to y)
            sleep(1)
            touch(w * 0.4f to y, w * 0.6f to y)
            sleep(1)
            val left = middle(wait(By.desc(say("mouse_left"))))
            fingers(listOf(left, w * 0.7f to y), List(20) { w * (0.7f - it * 0.015f) to y - it * 4 })
            sleep(1)
            on(By.desc(say("mouse_middle"))) { it.click() }
            // on the picture: a finger moves it, a tap clicks there, held first it drags; the pad put away, the same
            dev.swipe(w / 2, (h * 0.3f).toInt(), w * 3 / 20, (h * 0.3f).toInt(), 20)
            sleep(1)
            shot("moved")
            touch(w / 2f to h * 0.3f)
            sleep(1)
            slid(List(20) { w * (0.4f + it * 0.01f) to h * (0.3f + it * 0.002f) }, 800)
            sleep(1)
            tap("bar-pad")
            check(dev.wait(Until.gone(By.desc(say("mouse_left"))), 5000)) { "the mouse's keys stay" }
            fingers(listOf(w * 0.45f to h * 0.4f, w * 0.55f to h * 0.4f), List(20) { w * (0.55f + it * 0.012f) to h * 0.4f }, 0)
            sleep(1)
            shot("no-pad")
            touch(w / 2f to h * 0.6f)
            sleep(1)
            tap("bar-pad")
            wait(By.desc(say("mouse_left")))
            tap("bar-windows")
            sleep(1)

            tap("menu")
            any("panel")
            shot("panel")
            tapWord("look_only")
            tap("menu")
            sleep(1)
            check(dev.findObject(By.desc(say("mouse_left"))) == null)
            touch(w / 2f to h * 0.3f)
            touch(w / 2f to y)
            dev.swipe(w / 2, (h * 0.3f).toInt(), w / 5, (h * 0.3f).toInt(), 20)
            sleep(1)
            shot("watching")
            tap("menu")
            tapWord("look_only")
            tapWord("rotate")
            sleep(3)
            check(dev.displayWidth > dev.displayHeight) { "not on its side" }
            shot("wide")
            tap("menu")
            word("keyboard")
            shot("wide-panel")
            tapWord("keyboard")
            tap("board-2")
            any("pad-3c")
            sleep(1)
            shot("wide-keys")
            press("3c")
            tap("board-1")
            any("shortcut-19")
            shot("wide-shortcuts")
            tap("board-2")
            tap("key-hide")
            tap("menu")
            tapWord("rotate")
            sleep(3)
            check(dev.displayWidth < dev.displayHeight) { "not upright" }

            tap("bar-keyboard")
            any("pad-1a")                           // (the page it had last)
            shot("keys-drawn")
            press("1a", ms = 1500)
            press("e0")
            press("1b")
            press("1b")
            press("e1", times = 2)
            sleep(1)
            shot("keys-shift")
            press("1d", times = 2)
            press("e1")
            // two at once: one held, the other touched
            fingers(listOf(middle(any("pad-04")), middle(any("pad-0f"))), listOf())
            press("01")
            any("pad-3e")
            sleep(1)
            shot("keys-more")
            press("3e")
            tap("board-1")
            any("shortcut-0")
            sleep(1)
            shot("shortcuts")
            tap("shortcut-0")
            tap("board-0")
            any("key-ctrl")
            fun write(f: InputConnection.() -> Unit) {
                for (i in 0 until 50) { if (TestKeyboard.now?.currentInputConnection != null) break; Thread.sleep(100) }
                ins.runOnMainSync { f(TestKeyboard.now!!.currentInputConnection) }
                Thread.sleep(200)
            }
            sleep(1)
            for (c in "hello") write { commitText("$c", 1) }
            write { setComposingText("n", 1) }
            write { setComposingText("ni hao", 1) }
            shot("composing")
            write { commitText("你好", 1) }
            write { deleteSurroundingText(1, 0) }
            tap("key-ctrl")
            shot("keys")
            write { commitText("c", 1) }
            tap("key-esc")
            tap("key-hide")
            sleep(1)
            shot("no-keys")
            dev.executeShellCommand("input keyboard keyevent KEYCODE_F6")
            sleep(1)
        } finally { dev.executeShellCommand("ime reset") }
    }

    /** A mouse: there, a button down (now) or up, its wheel. */
    private fun mouse(action: Int, x: Float, y: Float, buttons: Int = 0, wheel: Float = 0f, down: Long = SystemClock.uptimeMillis()) {
        val p = arrayOf(MotionEvent.PointerProperties().apply { id = 0; toolType = MotionEvent.TOOL_TYPE_MOUSE })
        val c = arrayOf(MotionEvent.PointerCoords().apply { this.x = x; this.y = y; pressure = if (buttons != 0) 1f else 0f; size = 1f; setAxisValue(MotionEvent.AXIS_VSCROLL, wheel) })
        val e = MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, 1, p, c, 0, buttons, 1f, 1f, 0, 0, InputDevice.SOURCE_MOUSE, 0)
        ins.uiAutomation.injectInputEvent(e, true)
        e.recycle()
    }
    private fun click(x: Float, y: Float, button: Int, to: Pair<Float, Float>? = null) {
        val t = SystemClock.uptimeMillis()
        mouse(MotionEvent.ACTION_HOVER_MOVE, x, y)
        mouse(MotionEvent.ACTION_DOWN, x, y, button, down = t)
        if (to != null) for (i in 1..20) { mouse(MotionEvent.ACTION_MOVE, x + (to.first - x) * i / 20, y + (to.second - y) * i / 20, button, down = t); Thread.sleep(16) }
        Thread.sleep(60)
        mouse(MotionEvent.ACTION_UP, to?.first ?: x, to?.second ?: y, 0, down = t)
    }

    /** A tablet with a mouse, a keyboard and a trackpad: the script works the last two when it sees the pictures keys-1 and
     *  keys-2. The list and a computer's page side by side. */
    @Test fun tablet() {
        direct()
        any("menu", 20)
        sleep(2)
        val w = dev.displayWidth.toFloat()
        val h = dev.displayHeight.toFloat()
        mouse(MotionEvent.ACTION_HOVER_ENTER, w * 0.4f, h * 0.5f)
        for (i in 0..10) { mouse(MotionEvent.ACTION_HOVER_MOVE, w * (0.4f + i * 0.01f), h * 0.5f); Thread.sleep(16) }
        sleep(1)
        shot("hover")
        click(w * 0.5f, h * 0.5f, MotionEvent.BUTTON_PRIMARY)
        sleep(1)
        click(w * 0.6f, h * 0.5f, MotionEvent.BUTTON_SECONDARY)
        sleep(1)
        click(w * 0.3f, h * 0.4f, MotionEvent.BUTTON_PRIMARY, w * 0.6f to h * 0.6f)
        sleep(1)
        repeat(3) { mouse(MotionEvent.ACTION_SCROLL, w * 0.5f, h * 0.5f, wheel = -1f); Thread.sleep(80) }
        sleep(1)
        shot("keys-1")
        sleep(12)
        shot("larger")
        tap("menu")
        any("panel")
        tapWord("whole")                                                  // (the trackpad's pinch made it larger)
        shot("tablet-panel")
        val n = any("panel").visibleBounds
        click(n.left + 40f, n.top + 20f, MotionEvent.BUTTON_PRIMARY)      // (on the panel, between its buttons: not the computer's)
        tapWord("keyboard")
        tap("board-2")
        any("pad-3b")
        sleep(1)
        shot("tablet-keys")
        press("3b")
        tap("key-hide")
        tap("menu")
        tap("typing")
        dev.click((w * 0.1f).toInt(), (h * 0.5f).toInt())                // (beside it: it closes)
        check(dev.wait(Until.gone(By.res("panel")), 5000)) { "the panel stays" }
        sleep(1)
        shot("keys-2")
        sleep(4)
        tap("menu")
        tapWord("disconnect")
        any("computer-${arg("direct")}")
        any("enter")
        shot("two")
    }

    /** The website's and the film's picture of it (site/tools/phone.sh): a computer's screen with the pad below. */
    @Test fun site() {
        launch()
        tap("settings")
        type("platform-address", arg("platform"))
        tap("platform-use")
        type("login-name", "lab")
        type("login-password", arg("login"))
        tap("login")
        any("account")
        tap("back")
        repeat(4) {                              // (the pad's hints go after the first ones)
            tap(if (it == 0) "new" else "computer-${arg("number")}", 40)
            if (it == 0) {
                type("target", arg("number"))
                type("secret", arg("code"))
                type("password", arg("password"))
                tapWord("remember")
                tap("connect")
            }
            any("menu", 30)
            sleep(3)
            if (it < 3) tool("disconnect")
        }
        sleep(4)
        shot("android-pad")
    }
}
