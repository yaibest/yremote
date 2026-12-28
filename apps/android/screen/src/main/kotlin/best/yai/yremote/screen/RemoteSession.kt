// One computer looked at: the engine's yr_phone (libyremote viewer/phone.h) for Kotlin and Compose. The main thread's; the
// engine's news comes from its threads and is brought here once at a time.
package best.yai.yremote.screen

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.os.Looper
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.os.HandlerCompat
import best.yai.yremote.engine.Engine
import best.yai.yremote.engine.Yr
import org.json.JSONObject
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicLong

/** What may fail without harm: the system refuses, a page is not there. */
inline fun quietly(f: () -> Unit) { try { f() } catch (_: Exception) {} }

enum class RemoteState { CONNECTING, ASKING, LIVE, REFUSED, CLOSED }

/** Milliseconds, the middle of the last ones (0: none measured). */
data class RemoteFigures(
    val fps: Double = 0.0, val rtt: Int = 0, val decode: Double = 0.0, val show: Double = 0.0, val input: Double = 0.0, val kbps: Double = 0.0,
    val width: Int = 0, val height: Int = 0, val decoded: Long = 0, val failed: Long = 0,
)

data class RemoteSize(val w: Int, val h: Int)
/** What the display over there can show: its own setting, what it shows now, the one that fits this screen best, all of them. */
class RemoteSizes(val own: RemoteSize, val now: RemoteSize, val fit: RemoteSize?, val all: List<RemoteSize>)

/** open: which computer and how is the caller's to say; it calls Engine.open with what it is given (its last: where a
 *  failure's words go) and gives back what that gave. Throws, with those words, when it could not begin. */
class RemoteSession(
    context: Context, sound: Boolean = true, toolsOnly: Boolean = false,
    open: (key: Long, touch: Int, sound: Boolean, toolsOnly: Boolean, why: Array<ByteArray?>) -> Long,
) : Engine.Ear {
    var state by mutableStateOf(RemoteState.CONNECTING); private set
    var why by mutableStateOf(""); private set
    var hostName by mutableStateOf(""); private set
    var os by mutableIntStateOf(0); private set                   // Yr.OS_*, 0 not known yet
    val mac get() = os <= Yr.OS_MAC                               // the other computer is one (or has not said)
    var displays by mutableIntStateOf(0); private set
    var display by mutableIntStateOf(0); private set
    var canControl by mutableStateOf(false); private set
    var mods by mutableIntStateOf(0); private set                 // a bit each from HID usage 0xE0
    var locked by mutableIntStateOf(0); private set               // those of them that stay so
    var seen by mutableStateOf(false); private set                // a picture came
    var files by mutableStateOf(false); private set               // the tools granted, and the host has them
    var terminals by mutableStateOf(false); private set
    var sas by mutableStateOf(false); private set
    var modes by mutableStateOf(false); private set               // the display can be given another resolution (sizes, size)
    var zoomed by mutableStateOf(false); private set              // larger than whole here
    var picture by mutableStateOf(!toolsOnly); private set        // false: opened for the tools only, so far
    var figures by mutableStateOf(RemoteFigures()); private set
    var keyboard by mutableStateOf(false)
    var board by mutableIntStateOf(BoardPage.TYPING)              // which page of it
    private var directly by mutableStateOf(context.resources.configuration.smallestScreenWidthDp >= 600)
    private var quiet by mutableStateOf(false)
    private var how by mutableIntStateOf(Yr.Q_SHARP)
    private var watched by mutableStateOf(false)

    var direct: Boolean
        get() = directly
        set(v) { directly = v; if (h != 0L) Engine.touchMode(h, if (v) Yr.TOUCH_DIRECT else Yr.TOUCH_PAD) }
    /** Only watched: nothing is sent, the fingers move the picture here. */
    var lookOnly: Boolean
        get() = watched
        set(v) { if (watched != v) { watched = v; if (h != 0L) { Engine.lookOnly(h, v); onNews?.invoke() } } }
    /** What the fingers and keys do reaches the other computer. */
    val acts get() = canControl && !watched
    var speed = 1f                                                // the pad's pointer: Yr.SPEED_*
        set(v) { field = v; if (h != 0L) Engine.speed(h, v) }
    var keymap = Yr.KM_AUTO                                       // a real keyboard's: Yr.KM_*
        set(v) { field = v; if (h != 0L) Engine.keymap(h, v) }
    /** With a real keyboard: what types goes through this device's input method, and as text. */
    var typing by mutableStateOf(false)
    var muted: Boolean
        get() = quiet
        set(v) { quiet = v; if (h != 0L) Engine.volume(h, if (v) 0f else 1f) }
    var quality: Int                                              // Yr.Q_*
        get() = how
        set(v) { how = v; if (h != 0L) Engine.quality(h, v) }

    /** The tools' own (an app that has them): what came; the tasks' list changed. */
    var sink: Engine.Sink? = null
    var onTasks: (() -> Unit)? = null

    /** The engine's; 0 once it is closed. */
    var h = 0L; private set
    internal var cursor = Yr.CK_ARROW
    internal var painter = 0L
    internal var onNews: (() -> Unit)? = null        // the screen's: look for a picture
    internal var onSign: ((Int) -> Unit)? = null
    private val key = keys.incrementAndGet()
    private val clips = context.applicationContext.getSystemService(ClipboardManager::class.java)
    private val due = AtomicBoolean()
    private var asked = 0L
    private var frames = 0.0
    private var bytes = 0.0
    private val stats = DoubleArray(7)
    private val glass = DoubleArray(2)

    init {
        Engine.ears[key] = this
        val why = arrayOfNulls<ByteArray>(1)
        h = open(key, if (directly) Yr.TOUCH_DIRECT else Yr.TOUCH_PAD, sound, toolsOnly, why)
        if (h == 0L) {
            Engine.ears.remove(key)
            throw IllegalStateException(why[0]?.let { String(it) } ?: "")
        }
        heard()
    }

    fun close() {
        if (h == 0L) return
        onNews = null
        Engine.ears.remove(key)
        val q = h
        h = 0
        Engine.close(q)          // (no news after this)
    }

    // MARK: the engine's news

    override fun news() {
        if (due.compareAndSet(false, true)) main.post { due.set(false); heard() }
    }
    override fun sign(what: Int) {
        main.post { if (what == Yr.TS_KEYS) keyboard = !keyboard else onSign?.invoke(what) }
    }
    override fun clip(text: String) {
        main.post { quietly { clips.setPrimaryClip(ClipData.newPlainText("YRemote", text)) } }
    }

    private fun heard() {
        if (h == 0L) return
        val l = Engine.look(h)?.let { JSONObject(String(it)) }
        if (l != null) {
            cursor = l.getInt("cursor")
            state = RemoteState.entries.getOrElse(l.getInt("state")) { RemoteState.CLOSED }
            why = l.getString("why")
            hostName = l.getString("host")
            os = l.getInt("os")
            displays = l.getInt("displays")
            display = l.getInt("display")
            canControl = l.getInt("grant") and Yr.PERM_CONTROL != 0
            mods = l.getInt("mods")
            locked = l.getInt("locked")
            files = l.getBoolean("files")
            terminals = l.getBoolean("terms")
            sas = l.getBoolean("sas")
            modes = l.getBoolean("modes")
        }
        Engine.events(h, sink ?: nobody)
        if (h != 0L && l?.getBoolean("tasks") == true) onTasks?.invoke()
        onNews?.invoke()
    }

    internal fun zoomedTo(z: Float) { val on = z > 1.01f; if (zoomed != on) zoomed = on }

    internal fun pictureSize(wh: Int) {
        if (!seen) seen = true
        val w = wh ushr 16
        val ht = wh and 0xffff
        if (figures.width != w || figures.height != ht) figures = figures.copy(width = w, height = ht)
    }

    /** Once a second or so, while somebody looks at the figures. */
    fun measure() {
        if (h == 0L) return
        Engine.stats(h, stats)
        if (painter != 0L) Engine.painterFigures(painter, glass)
        val now = SystemClock.elapsedRealtimeNanos()
        val dt = (now - asked) / 1e9
        val first = asked == 0L
        figures = figures.copy(
            fps = if (first) 0.0 else (stats[0] - frames) / dt, kbps = if (first) 0.0 else (stats[2] - bytes) * 8 / 1000 / dt,
            rtt = stats[3].toInt(), decode = stats[4], show = glass[0], input = glass[1], decoded = stats[0].toLong(), failed = stats[1].toLong(),
        )
        asked = now
        frames = stats[0]
        bytes = stats[2]
    }

    // MARK: what the person does

    fun text(s: String) { if (h != 0L) Engine.text(h, s.toByteArray()) }
    fun tapKey(usage: Int) { if (h != 0L) Engine.tapKey(h, usage) }
    /** A real keyboard's. False: it is this device's input method's. */
    fun key(usage: Int, down: Boolean, composing: Boolean = false): Boolean {
        if (h == 0L) return true
        val took = Engine.key(h, usage, down, composing)
        onNews?.invoke()                                          // (a key held is sent again by the frames)
        return took
    }
    internal fun types(on: Boolean) { if (h != 0L) Engine.typing(h, on) }
    /** A button on the screen (Yr.BTN_*), where the pointer is. */
    fun button(b: Int, down: Boolean) { if (h != 0L) { Engine.button(h, b, down); onNews?.invoke() } }
    /** Every window side by side, or the bare desktop. */
    fun windows() { if (h != 0L) Engine.desk(h, Yr.PD_WINDOWS) }
    fun desktop() { if (h != 0L) Engine.desk(h, Yr.PD_DESKTOP) }
    fun sizes(): RemoteSizes? {
        val v = (if (h != 0L) Engine.modes(h) else null) ?: return null
        val l = List(v.size / 2) { RemoteSize(v[2 * it], v[2 * it + 1]) }
        return RemoteSizes(l[0], l[1], l[2].takeIf { it.w > 0 }, l.drop(3))
    }
    /** null: the computer's own again. */
    fun size(s: RemoteSize?) { if (h != 0L) Engine.mode(h, s?.w ?: 0, s?.h ?: 0) }
    /** A finger on a key of the drawn keyboard, or off it. */
    internal fun padKey(usage: Int, down: Boolean) { if (h != 0L) { Engine.padKey(h, usage, down); onNews?.invoke() } }
    internal fun shortcut(i: Int) { if (h != 0L) Engine.shortcut(h, i) }
    fun mod(usage: Int) { if (h != 0L) Engine.mod(h, usage) }
    fun paste(context: Context) {
        val s = clips.primaryClip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(context)?.toString()
        if (h != 0L && !s.isNullOrEmpty()) Engine.clipSend(h, s.toByteArray())
    }
    fun showDisplay(i: Int) { if (h != 0L) Engine.display(h, i) }
    fun zoom(z: Float) { if (h != 0L) { Engine.zoom(h, z); onNews?.invoke() } }
    /** The picture too, of a session opened for its tools. */
    fun showPicture() { if (h != 0L && !picture) { picture = true; Engine.pictureOn(h) } }
    /** Another page in front: the picture stops meanwhile, the connection and the tools go on. */
    fun cover(on: Boolean) { if (h != 0L) Engine.cover(h, on) }
    fun sendSAS() { if (h != 0L) Engine.sas(h) }
    /** The path it took (YR_PATH_*). Waits for the engine a moment: not each frame. */
    val path: Int get() { if (h == 0L) return 0; Engine.stats(h, stats); return stats[5].toInt() }
    fun away() { if (h != 0L) Engine.away(h) }
    fun back(seconds: Double) { if (h != 0L) Engine.back(h, seconds) }
    fun networkChanged() { if (h != 0L) Engine.networkChanged(h) }
    /** A finger that is not there (the measuring run). */
    fun pretend(what: Int, x: Float, y: Float) {
        if (h == 0L) return
        Engine.fingers(h, what, intArrayOf(9999), floatArrayOf(x, y), 1, SystemClock.uptimeMillis() / 1000.0)
        onNews?.invoke()
    }

    private companion object {
        val keys = AtomicLong()
        // (async: a picture does not wait behind the frame being laid out)
        val main = HandlerCompat.createAsync(Looper.getMainLooper())
        val nobody = object : Engine.Sink {
            override fun files(json: ByteArray) {}
            override fun terminal(kind: Int, term: Int, why: Int, status: Int, lost: Boolean, locked: Boolean, data: ByteArray?) {}
        }
    }
}
