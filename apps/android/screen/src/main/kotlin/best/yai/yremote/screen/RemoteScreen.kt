// The screen for Compose: the view, and the keyboard's pages: over the phone's own the bar of keys, or one of the drawn ones.
package best.yai.yremote.screen

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.navigationBars
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.union
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView

private val BACK = Color(0xFF1B1D20)

/** low: how much of its lower part (dp) something else is drawn over (a pad): the picture is above it, the fingers there are the
 *  screen's all the same. fill: the picture as high as what is left (yr_touch_fill). split: a pad is under it, and the
 *  picture's fingers are its own (yr_touch_split). front: a real keyboard's keys are its. board: where the keyboard's drawn
 *  pages are, when one of them is shown (session.keyboard, .board). */
@Composable
fun RemoteScreen(session: RemoteSession, words: BoardWords, modifier: Modifier = Modifier, low: Float = 0f, fill: Boolean = false, split: Boolean = false, front: Boolean = true, keys: MouseKeys? = null, board: BoardAt? = null) {
    val density = LocalDensity.current
    val under = WindowInsets.ime.union(WindowInsets.navigationBars)
    val ime = WindowInsets.ime.getBottom(density) > 0
    var up by remember { mutableStateOf(false) }
    LaunchedEffect(ime) {                     // (put away by its own key or a gesture: the bar goes too)
        if (ime) up = true else if (up) { up = false; if (session.board == BoardPage.TYPING) session.keyboard = false }
    }
    BoxWithConstraints(modifier.background(Color.Black)) {
        val typing = session.keyboard && session.board == BoardPage.TYPING
        val beside = maxWidth >= 600.dp       // (the pages' names beside the keys: a phone on its side has no height to give)
        val wide = maxWidth.value
        val over = if (typing) under.getBottom(density) / density.density + if (beside) 44f else 80f else 0f
        AndroidView({ ScreenView(it, session) }, Modifier.fillMaxSize().testTag("screen"), onRelease = { it.end() }) {
            it.keys(keys)
            it.pad(board?.takeIf { session.board == BoardPage.KEYS }, wide)
            it.follow(typing, maxOf(over, low), low, fill, split, front)
        }
        if (typing) Column(Modifier.align(Alignment.BottomCenter).background(BACK).windowInsetsPadding(under)) {
            @Composable fun bar(m: Modifier) = KeyBar(session.mods, session.mac, m, session.locked, hide = null) { if (it.usage >= 0xe0) session.mod(it.usage) else session.tapKey(it.usage) }
            if (beside) Row { Tabs(session, words, Modifier.width(290.dp).height(44.dp)); bar(Modifier.weight(1f)) }
            else { Tabs(session, words, Modifier.fillMaxWidth().height(36.dp)); bar(Modifier) }
        }
        if (board != null) Column(Modifier.align(Alignment.BottomCenter).padding(bottom = board.bottom.dp).fillMaxWidth().height(board.height.dp).testTag("board")) {
            val back = Color(0xFF171717).copy(alpha = if (board.glass) 0.35f else 1f)
            Tabs(session, words, Modifier.fillMaxWidth().background(back).height(board.tabs.dp))
            if (session.board == BoardPage.SHORTCUTS) Box(Modifier.weight(1f).background(back)) { Shortcuts(session, words, board.glass, Modifier) }
        }
    }
}
