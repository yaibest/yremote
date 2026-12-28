// The run that measures by itself and the tests' arguments; nothing in it without them, and none are taken in a release
// (any app could give them).
package best.yai.yremote

import android.content.Intent
import android.os.Handler
import android.os.Looper
import android.util.Log
import best.yai.yremote.screen.RemoteSession
import best.yai.yremote.screen.RemoteState
import java.util.Locale
import kotlin.math.cos
import kotlin.math.sin

/** The measuring run (docs/lab.md "手机"), am start's extras: direct host:port, key K [password P] [seconds 20] [still 1]:
 *  connects by itself, moves the pointer round and round, logs the figures each second and ends. */
class Auto(i: Intent?) {
    val target = i?.getStringExtra("direct")
    val key = i?.getStringExtra("key") ?: ""
    val password = i?.getStringExtra("password") ?: ""
    val folder = i?.getStringExtra("folder")             // (opened there, never in the person's own folders)
    private val seconds = i?.getStringExtra("seconds")?.toIntOrNull() ?: 20
    private val still = i?.hasExtra("still") == true
    private var at = 0
    private var n = 0
    private var turn = 0.0
    private val main = Handler(Looper.getMainLooper())
    private val PAD = 620f                               // (on the pad of a phone held upright: on the picture a finger moves that)
    var used = false                                     // it connected once
    val on get() = target != null

    fun start(s: RemoteSession) {
        if (!on || still) return
        habits.direct = false                            // (its own: App.start)
        main.post(object : Runnable {
            override fun run() {
                if (s.h == 0L) return
                main.postDelayed(this, 16)
                if (s.state != RemoteState.LIVE) return
                if (n % 120 == 0) { s.pretend(2, 0f, 0f); s.pretend(0, 200f, PAD) }     // (put down again: after the app was away too)
                n++
                turn += 0.08
                s.pretend(1, (200 + 80 * cos(turn)).toFloat(), (PAD + 80 * sin(turn)).toFloat())
            }
        })
    }

    fun second(s: RemoteSession) {
        if (!on || s.h == 0L) return
        at++
        val f = s.figures
        Log.i("yremote-auto", String.format(Locale.ROOT, "%d: state %d %dx%d fps %.0f kbps %.0f rtt %d decode %.1f show %.1f input %.1f decoded %d failed %d %s",
            at, s.state.ordinal, f.width, f.height, f.fps, f.kbps, f.rtt, f.decode, f.show, f.input, f.decoded, f.failed, s.why))
        if (at >= seconds) { s.close(); Log.i("yremote-auto", "done") }
    }
}
