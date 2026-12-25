// The screen for Compose: the view, and over the phone's keyboard the bar of keys.
package best.yai.yremote.screen

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.navigationBars
import androidx.compose.foundation.layout.union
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

@Composable
fun RemoteScreen(session: RemoteSession, modifier: Modifier = Modifier) {
    val density = LocalDensity.current
    val under = WindowInsets.ime.union(WindowInsets.navigationBars)
    val ime = WindowInsets.ime.getBottom(density) > 0
    var up by remember { mutableStateOf(false) }
    LaunchedEffect(ime) {                     // (put away by its own key or a gesture: the bar goes too)
        if (ime) up = true else if (up) { up = false; session.keyboard = false }
    }
    Box(modifier.background(Color.Black)) {
        val over = if (session.keyboard) under.getBottom(density) / density.density + 44f else 0f
        AndroidView({ ScreenView(it, session) }, Modifier.fillMaxSize().testTag("screen"), onRelease = { it.end() }) { it.follow(session.keyboard, over) }
        if (session.keyboard) KeyBar(session.mods, session.mac, Modifier.align(Alignment.BottomCenter).windowInsetsPadding(under), { session.keyboard = false }) {
            if (it.usage >= 0xe0) session.mod(it.usage) else session.tapKey(it.usage)
        }
    }
}
