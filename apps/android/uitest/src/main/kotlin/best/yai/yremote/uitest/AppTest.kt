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
    private fun wait(s: BySelector, seconds: Int = 15): UiObject2 = dev.wait(Until.findObject(s), seconds * 1000L) ?: run { shot("failed"); throw AssertionError("not there: $s") }
    private fun any(id: String, seconds: Int = 15) = wait(By.res(id), seconds)
    /** The app's own word (the names of res/values/words.xml), in the language the run has; up to what it puts in. */
    private val words by lazy {
        val c = Configuration(ins.context.resources.configuration).apply { setLocale(Locale.forLanguageTag(env.getString("lang") ?: "en-US")) }
        ins.context.createPackageContext(APP, 0).createConfigurationContext(c).resources
    }
    private fun say(name: String): String = words.getString(words.getIdentifier(name, "string", APP).also { check(it != 0) { "no word $name" } }).substringBefore("%1")
    private fun word(name: String, seconds: Int = 15) = wait(By.text(say(name)), seconds)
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
    /** Its files or its terminals, from the menu over the picture. */
    private fun tool(name: String) {
        tap("menu", 20)
        tapWord(name)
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
        word("keyboard")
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
        starts("tk_done")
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
        tap("computer-${arg("number")}")        // (paired: no code; the password was not kept: asked)
        type("ask-password", arg("password"))
        tapWord("remember")
        tap("again")
        repeat(2) {                             // (kept now: straight in the second time)
            tap("menu", 20)
            word("keyboard", 20)                // (only there once it may be controlled)
            tapWord("disconnect")
            if (it == 0) tap("computer-${arg("number")}")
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
        starts("tk_done", 150)
        shot("done")
    }

    private fun direct() = launch("direct" to arg("direct"), "key" to arg("key"), "password" to arg("password"), "still" to "1", "seconds" to "600")

    /** The back key over the picture is the phone's: the menu. */
    @Test fun back() {
        direct()
        any("menu", 20)
        sleep(2)
        dev.pressKeyCode(KeyEvent.KEYCODE_BACK)
        tapWord("disconnect")
        any("settings")
    }

    /** Fingers on the glass, all at once: down, a moment, up. */
    private fun touch(vararg at: Pair<Float, Float>) {
        val t = SystemClock.uptimeMillis()
        fun send(action: Int, n: Int, ms: Long) {
            val p = Array(n) { MotionEvent.PointerProperties().apply { id = it; toolType = MotionEvent.TOOL_TYPE_FINGER } }
            val c = Array(n) { MotionEvent.PointerCoords().apply { x = at[it].first; y = at[it].second; pressure = 1f; size = 1f } }
            val e = MotionEvent.obtain(t, t + ms, action, n, p, c, 0, 0, 1f, 1f, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0)
            ins.uiAutomation.injectInputEvent(e, true)
            e.recycle()
        }
        send(MotionEvent.ACTION_DOWN, 1, 0)
        for (i in 1 until at.size) send(MotionEvent.ACTION_POINTER_DOWN or (i shl MotionEvent.ACTION_POINTER_INDEX_SHIFT), i + 1, 5)
        Thread.sleep(40)
        for (i in at.size - 1 downTo 1) send(MotionEvent.ACTION_POINTER_UP or (i shl MotionEvent.ACTION_POINTER_INDEX_SHIFT), i + 1, 45)
        send(MotionEvent.ACTION_UP, 1, 50)
    }

    /** The pointer, a click, a right click; the keyboard: letters, a word composed, the bar's keys; a real keyboard's. */
    @Test fun fingersAndKeys() {
        dev.executeShellCommand("ime enable ${TestKeyboard.ID}")
        dev.executeShellCommand("ime set ${TestKeyboard.ID}")
        try {
            direct()
            any("menu", 20)
            sleep(2)
            val w = dev.displayWidth
            val h = dev.displayHeight
            dev.swipe(w / 2, h / 2, w * 7 / 10, h * 11 / 20, 20)
            sleep(1)
            touch(w / 2f to h / 2f)
            sleep(1)
            touch(w * 0.4f to h / 2f, w * 0.6f to h / 2f)
            sleep(1)
            tap("menu")
            tapWord("keyboard")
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
            dev.executeShellCommand("input keyboard keyevent KEYCODE_F5")
            sleep(1)
        } finally { dev.executeShellCommand("ime reset") }
    }
}
