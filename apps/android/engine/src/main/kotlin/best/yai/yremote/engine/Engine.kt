// The engine for Kotlin (src/main/c/jni.c): text as UTF-8 bytes, what has many fields as JSON. Every call on the main
// thread; news, sign and clip come from any and are brought there by whoever listens. No rule here.
package best.yai.yremote.engine

import android.content.Context
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.os.Build
import android.view.Surface
import java.io.ByteArrayOutputStream
import java.net.HttpURLConnection
import java.net.Inet6Address
import java.net.InetAddress
import java.net.URL
import java.util.concurrent.ConcurrentHashMap

object Engine {
    init { System.loadLibrary("yremote_jni") }

    interface Ear {                               // any thread
        fun news()
        fun sign(what: Int) {}
        fun clip(text: String) {}
    }
    interface Sink {                              // in Engine.events
        fun files(json: ByteArray)
        fun terminal(kind: Int, term: Int, why: Int, status: Int, lost: Boolean, locked: Boolean, data: ByteArray?)
    }
    /** who hears a session (its key), or the book (0) */
    val ears = ConcurrentHashMap<Long, Ear>()

    private var started = false
    /** once, before anything else: the decoders this phone has, the book's folder */
    fun start(c: Context, dir: String, name: String) {
        if (started) return
        started = true
        decoders()
        bookOpen(dir.toByteArray(), name.toByteArray())
    }

    // MARK: the engine calls these (by name: consumer-rules.pro keeps them)

    @JvmStatic fun news(key: Long) { ears[key]?.news() }
    @JvmStatic fun sign(key: Long, what: Int) { ears[key]?.sign(what) }
    @JvmStatic fun clip(key: Long, text: ByteArray) { ears[key]?.clip(String(text)) }

    private const val HTTP_MAX = 256 shl 10       // (os/fetch.h YR_HTTP_BODY_MAX: a longer answer fails)
    @JvmStatic fun http(url: ByteArray, body: ByteArray?, timeout: Int): ByteArray {
        fun four(n: Int) = byteArrayOf((n shr 24).toByte(), (n shr 16).toByte(), (n shr 8).toByte(), n.toByte())
        return try {
            val u = URL(String(url))
            // (plain HTTP only to a platform of one's own on this network, as on the iPhone; the manifest allows it as a whole)
            if (u.protocol != "https") InetAddress.getByName(u.host).let {
                if (!(it.isLoopbackAddress || it.isSiteLocalAddress || it.isLinkLocalAddress || it is Inet6Address && it.address[0].toInt() and 0xfe == 0xfc)) error("not over https")
            }
            val c = u.openConnection() as HttpURLConnection
            try {
                c.connectTimeout = timeout * 1000
                c.readTimeout = timeout * 1000
                if (body != null) {
                    c.doOutput = true
                    c.setRequestProperty("Content-Type", "application/json")
                    c.outputStream.use { it.write(body) }
                }
                val status = c.responseCode
                val out = ByteArrayOutputStream()
                (if (status >= 400) c.errorStream else c.inputStream)?.use { s ->
                    val b = ByteArray(16384)
                    while (true) {
                        val n = s.read(b)
                        if (n < 0) break
                        out.write(b, 0, n)
                        if (out.size() > HTTP_MAX) error("the answer is too long")
                    }
                }
                four(status) + out.toByteArray()
            } finally { c.disconnect() }
        } catch (e: Exception) { four(-1) + (e.message?.replace(" /", " ") ?: e.javaClass.simpleName).toByteArray() }   // (an address without a name is written "/1.2.3.4")
    }

    /** The best decoder of each kind the engine knows: in hardware, one made for low latency first (a phone may have two). */
    private fun decoders() {
        val all = MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos.filter { !it.isEncoder }
        for ((codec, mime) in listOf(1 to "video/avc", 2 to "video/hevc")) {       // (base/codec.h YR_CODEC_*)
            fun quick(i: MediaCodecInfo) = Build.VERSION.SDK_INT >= 30 &&
                i.getCapabilitiesForType(mime).isFeatureSupported(MediaCodecInfo.CodecCapabilities.FEATURE_LowLatency)
            fun hard(i: MediaCodecInfo) = if (Build.VERSION.SDK_INT >= 29) i.isHardwareAccelerated
                else !(i.name.startsWith("OMX.google.") || i.name.startsWith("c2.android."))
            val i = all.filter { x -> x.supportedTypes.any { it.equals(mime, true) } && !x.name.endsWith(".secure") }
                .sortedWith(compareByDescending<MediaCodecInfo> { hard(it) }.thenByDescending { quick(it) }).firstOrNull() ?: continue
            val v = i.getCapabilitiesForType(mime).videoCapabilities ?: continue
            decoder(codec, i.name.toByteArray(), v.supportedWidths.upper, v.supportedHeights.upper, 60, hard(i))
        }
    }
    private external fun decoder(codec: Int, name: ByteArray, w: Int, h: Int, fps: Int, hw: Boolean)

    // MARK: the book (viewer/book.h)

    private external fun bookOpen(dir: ByteArray, name: ByteArray)
    external fun bookList(): ByteArray?
    external fun bookPlatform(): ByteArray?
    external fun bookPlatformUse(address: ByteArray, id: ByteArray)
    external fun bookPlatformClear()
    external fun bookAccount(): ByteArray?
    external fun bookLogin(login: ByteArray, password: ByteArray)
    const val LINK = 0; const val LINK_STOP = 1; const val LOGOUT = 2; const val REFRESH = 3
    external fun bookAccountDo(what: Int)
    external fun bookSave(target: ByteArray, name: ByteArray, on: Boolean): Boolean
    external fun bookRename(target: ByteArray, note: ByteArray)
    external fun bookForget(target: ByteArray)
    external fun bookClear()
    external fun bookReached(target: ByteArray, name: ByteArray, os: Int, path: Int)
    external fun target(typed: ByteArray): ByteArray
    external fun numberText(n: Long): ByteArray
    external fun invite(text: ByteArray): ByteArray?

    // MARK: a session (viewer/phone.h)

    external fun open(key: Long, target: ByteArray, secret: ByteArray, password: ByteArray, name: ByteArray, touch: Int, sound: Boolean, toolsOnly: Boolean, why: Array<ByteArray?>): Long
    external fun close(h: Long)
    external fun look(h: Long): ByteArray?
    external fun events(h: Long, sink: Sink)
    external fun stats(h: Long, out: DoubleArray)
    external fun painterNew(): Long
    external fun painterFree(p: Long)
    external fun painterSurface(p: Long, s: Surface?)
    external fun painterFigures(p: Long, out: DoubleArray)
    external fun show(h: Long, painter: Long, density: Float, at: FloatArray): Int
    external fun area(h: Long, w: Float, ht: Float, density: Float, cover: Float)
    external fun zoom(h: Long, z: Float)
    external fun fill(h: Long, on: Boolean)
    external fun split(h: Long, on: Boolean)
    external fun speed(h: Long, s: Float)
    external fun lookOnly(h: Long, on: Boolean)
    external fun touchMode(h: Long, mode: Int)
    external fun fingers(h: Long, what: Int, ids: IntArray, xy: FloatArray, n: Int, now: Double)
    external fun tick(h: Long, now: Double): Boolean
    external fun button(h: Long, b: Int, down: Boolean)
    external fun mouse(h: Long, x: Float, y: Float)
    external fun mouseGone(h: Long)
    external fun mouseButton(h: Long, b: Int, down: Boolean, x: Float, y: Float)
    external fun wheel(h: Long, dx: Float, dy: Float, notches: Boolean)
    external fun wheelRun(h: Long, vx: Float, vy: Float, now: Double)
    external fun pinch(h: Long, factor: Float, x: Float, y: Float)
    /** false: it is this device's input method's */
    external fun key(h: Long, usage: Int, down: Boolean, composing: Boolean): Boolean
    external fun keymap(h: Long, preset: Int)
    external fun typing(h: Long, on: Boolean)
    external fun desk(h: Long, what: Int)
    /** width and height each: its own, the one now, the one that fits (0, 0 none), then all; null none told */
    external fun modes(h: Long): IntArray?
    external fun mode(h: Long, w: Int, ht: Int)
    external fun tapKey(h: Long, usage: Int)
    external fun mod(h: Long, usage: Int)
    // (viewer/keypad.h) a row: usage and width each
    external fun padKey(h: Long, usage: Int, down: Boolean)
    external fun shortcut(h: Long, id: Int)
    external fun padRow(page: Int, row: Int): IntArray
    external fun padLabel(usage: Int, shift: Boolean, page: Int, os: Int): ByteArray
    external fun shortcutKeys(id: Int, os: Int): ByteArray
    external fun text(h: Long, text: ByteArray)
    external fun clipSend(h: Long, text: ByteArray)
    external fun display(h: Long, i: Int)
    external fun away(h: Long)
    external fun back(h: Long, seconds: Double)
    external fun networkChanged(h: Long)
    external fun pictureOn(h: Long)
    external fun cover(h: Long, on: Boolean)
    external fun volume(h: Long, v: Float)
    external fun quality(h: Long, q: Int)
    external fun sas(h: Long)

    // MARK: its files and terminals

    external fun fs(h: Long, op: Int, path: ByteArray, arg: ByteArray?): Int
    external fun move(h: Long, out: Boolean, paths: Array<ByteArray>, dir: ByteArray): Int
    external fun tasks(h: Long): ByteArray?
    external fun taskDo(h: Long, what: Int, id: Int, arg: Int)
    external fun join(dir: ByteArray, name: ByteArray): ByteArray
    external fun base(path: ByteArray): ByteArray
    external fun termOpen(h: Long, cols: Int, rows: Int): Int
    external fun termType(h: Long, term: Int, data: ByteArray)
    external fun termSize(h: Long, term: Int, cols: Int, rows: Int)
    external fun termAck(h: Long, term: Int, n: Int)
    external fun termClose(h: Long, term: Int)
}
