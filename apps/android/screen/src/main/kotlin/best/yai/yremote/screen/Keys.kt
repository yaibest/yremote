// A real keyboard's keys as the wire has them (HID usages), and the bar over the phone's with what it lacks.
package best.yai.yremote.screen

import android.view.KeyEvent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicText
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.KeyboardHide
import androidx.compose.foundation.Image
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

object HardKeys {
    private val map = IntArray(320).also { m ->
        for (i in 0..25) m[KeyEvent.KEYCODE_A + i] = 0x04 + i
        for (i in 1..9) { m[KeyEvent.KEYCODE_0 + i] = 0x1d + i; m[KeyEvent.KEYCODE_NUMPAD_0 + i] = 0x58 + i }
        for (i in 0..11) m[KeyEvent.KEYCODE_F1 + i] = 0x3a + i
        for ((k, u) in listOf(
            KeyEvent.KEYCODE_0 to 0x27, KeyEvent.KEYCODE_ENTER to 0x28, KeyEvent.KEYCODE_ESCAPE to 0x29, KeyEvent.KEYCODE_DEL to 0x2a,
            KeyEvent.KEYCODE_TAB to 0x2b, KeyEvent.KEYCODE_SPACE to 0x2c, KeyEvent.KEYCODE_MINUS to 0x2d, KeyEvent.KEYCODE_EQUALS to 0x2e,
            KeyEvent.KEYCODE_LEFT_BRACKET to 0x2f, KeyEvent.KEYCODE_RIGHT_BRACKET to 0x30, KeyEvent.KEYCODE_BACKSLASH to 0x31,
            KeyEvent.KEYCODE_SEMICOLON to 0x33, KeyEvent.KEYCODE_APOSTROPHE to 0x34, KeyEvent.KEYCODE_GRAVE to 0x35, KeyEvent.KEYCODE_COMMA to 0x36,
            KeyEvent.KEYCODE_PERIOD to 0x37, KeyEvent.KEYCODE_SLASH to 0x38, KeyEvent.KEYCODE_CAPS_LOCK to 0x39, KeyEvent.KEYCODE_SYSRQ to 0x46,
            KeyEvent.KEYCODE_SCROLL_LOCK to 0x47, KeyEvent.KEYCODE_BREAK to 0x48, KeyEvent.KEYCODE_INSERT to 0x49, KeyEvent.KEYCODE_MOVE_HOME to 0x4a,
            KeyEvent.KEYCODE_PAGE_UP to 0x4b, KeyEvent.KEYCODE_FORWARD_DEL to 0x4c, KeyEvent.KEYCODE_MOVE_END to 0x4d, KeyEvent.KEYCODE_PAGE_DOWN to 0x4e,
            KeyEvent.KEYCODE_DPAD_RIGHT to 0x4f, KeyEvent.KEYCODE_DPAD_LEFT to 0x50, KeyEvent.KEYCODE_DPAD_DOWN to 0x51, KeyEvent.KEYCODE_DPAD_UP to 0x52,
            KeyEvent.KEYCODE_NUM_LOCK to 0x53, KeyEvent.KEYCODE_NUMPAD_DIVIDE to 0x54, KeyEvent.KEYCODE_NUMPAD_MULTIPLY to 0x55,
            KeyEvent.KEYCODE_NUMPAD_SUBTRACT to 0x56, KeyEvent.KEYCODE_NUMPAD_ADD to 0x57, KeyEvent.KEYCODE_NUMPAD_ENTER to 0x58,
            KeyEvent.KEYCODE_NUMPAD_0 to 0x62, KeyEvent.KEYCODE_NUMPAD_DOT to 0x63, KeyEvent.KEYCODE_NUMPAD_EQUALS to 0x67,
            KeyEvent.KEYCODE_CTRL_LEFT to 0xe0, KeyEvent.KEYCODE_SHIFT_LEFT to 0xe1, KeyEvent.KEYCODE_ALT_LEFT to 0xe2, KeyEvent.KEYCODE_META_LEFT to 0xe3,
            KeyEvent.KEYCODE_CTRL_RIGHT to 0xe4, KeyEvent.KEYCODE_SHIFT_RIGHT to 0xe5, KeyEvent.KEYCODE_ALT_RIGHT to 0xe6, KeyEvent.KEYCODE_META_RIGHT to 0xe7,
        )) m[k] = u
    }
    /** 0: not a key of a keyboard (back, the volume). */
    fun usage(code: Int) = if (code in map.indices) map[code] else 0
}

data class BarKey(val name: String, val usage: Int)

private val barKeys = listOf(
    BarKey("esc", 0x29), BarKey("tab", 0x2b), BarKey("ctrl", 0xe0), BarKey("alt", 0xe2), BarKey("⌘", 0xe3), BarKey("⇧", 0xe1), BarKey("←", 0x50), BarKey("↓", 0x51),
    BarKey("↑", 0x52), BarKey("→", 0x4f), BarKey("del", 0x4c), BarKey("home", 0x4a), BarKey("end", 0x4d), BarKey("pgup", 0x4b), BarKey("pgdn", 0x4e),
) + (1..12).map { BarKey("F$it", 0x39 + it) }

/** The keys a phone's keyboard lacks; over the picture's keyboard, and an app's terminals have the same. mods: a bit each
 *  from usage 0xE0, those that are down; locked: that stay so. mac: the other computer is one (its ⌘ is the Windows key
 *  elsewhere). hide: null where the pages' names are beside it (Tabs): the F keys are on another page there. */
@Composable
fun KeyBar(mods: Int, mac: Boolean, modifier: Modifier = Modifier, locked: Int = 0, hide: (() -> Unit)?, tap: (BarKey) -> Unit) {
    Row(modifier.fillMaxWidth().background(Color(0xFF1B1D20)).height(44.dp), verticalAlignment = Alignment.CenterVertically) {
        Row(Modifier.weight(1f).horizontalScroll(rememberScrollState()).padding(horizontal = 6.dp), Arrangement.spacedBy(6.dp)) {
            for (k in barKeys) if (hide != null || k.usage !in 0x3a..0x45) {
                val stays = k.usage >= 0xe0 && locked shr (k.usage - 0xe0) and 1 != 0
                val on = k.usage >= 0xe0 && mods shr (k.usage - 0xe0) and 1 != 0
                Box(Modifier.height(34.dp).widthIn(min = 38.dp).clip(RoundedCornerShape(7.dp)).background(if (on) Color(0xFF3D6FC4) else Color(0xFF33363B))
                    .then(if (stays) Modifier.border(1.5.dp, Color.White, RoundedCornerShape(7.dp)) else Modifier)
                    .clickable { tap(k) }.testTag("key-${k.name}").padding(horizontal = 11.dp), Alignment.Center) {
                    BasicText(if (k.usage == 0xe3 && !mac) "win" else k.name, style = TextStyle(Color.White, 15.sp))
                }
            }
        }
        if (hide != null) Box(Modifier.size(48.dp, 44.dp).clickable(onClick = hide).testTag("key-hide"), Alignment.Center) {
            Image(Icons.Outlined.KeyboardHide, null, colorFilter = ColorFilter.tint(Color.White))
        }
    }
}
