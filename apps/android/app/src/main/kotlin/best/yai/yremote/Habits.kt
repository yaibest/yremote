// How this person likes to work, kept on this device and given to every session.
package best.yai.yremote

import android.content.SharedPreferences
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.edit
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.BoardPage
import best.yai.yremote.screen.RemoteSession
import kotlin.properties.ReadWriteProperty
import kotlin.reflect.KProperty

class Habits(private val p: SharedPreferences) {
    private inner class Kept<T>(first: T, private val put: SharedPreferences.Editor.(T) -> Unit) : ReadWriteProperty<Any?, T> {
        private var now by mutableStateOf(first)
        override fun getValue(thisRef: Any?, property: KProperty<*>) = now
        override fun setValue(thisRef: Any?, property: KProperty<*>, value: T) { now = value; p.edit { put(value) } }
    }
    private fun flag(k: String, d: Boolean) = Kept(p.getBoolean(k, d)) { putBoolean(k, it) }
    private fun count(k: String, d: Int) = Kept(p.getInt(k, d)) { putInt(k, it) }

    var direct by flag("touch-direct", app.resources.configuration.smallestScreenWidthDp >= 600)
    var speed by Kept(p.getFloat("pointer-speed", 1f)) { putFloat("pointer-speed", it) }
    var keysTall by flag("mouse-keys-tall", true)
    var keysWide by flag("mouse-keys-wide", false)
    var keymap by count("key-map", Yr.KM_AUTO)
    var typing by flag("typing", false)
    var board by count("board", BoardPage.TYPING)        // the keyboard's page
    var padSeen by count("pad-seen-2", 0)                // sessions with the pad: its hints go after the first ones

    fun give(s: RemoteSession) {
        if (s.direct != direct) s.direct = direct
        s.speed = speed
        s.keymap = keymap
        s.typing = typing
        s.board = board
    }
}
