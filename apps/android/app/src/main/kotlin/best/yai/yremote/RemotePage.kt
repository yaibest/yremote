// One computer: its picture with a menu over it, its files or its terminals in front, and what is said while there is none.
package best.yai.yremote

import android.net.ConnectivityManager
import android.net.Network
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.activity.compose.BackHandler
import androidx.activity.compose.LocalActivity
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.VolumeOff
import androidx.compose.material.icons.automirrored.outlined.VolumeUp
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.MoreHoriz
import androidx.compose.material.icons.outlined.ContentPaste
import androidx.compose.material.icons.outlined.DesktopWindows
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material.icons.outlined.HighQuality
import androidx.compose.material.icons.outlined.Keyboard
import androidx.compose.material.icons.outlined.KeyboardCommandKey
import androidx.compose.material.icons.outlined.Mouse
import androidx.compose.material.icons.outlined.QueryStats
import androidx.compose.material.icons.outlined.Terminal
import androidx.compose.material.icons.outlined.TouchApp
import androidx.compose.material.icons.outlined.ZoomOutMap
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LifecycleEventEffect
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.RemoteScreen
import best.yai.yremote.screen.RemoteSession
import best.yai.yremote.screen.RemoteState
import kotlinx.coroutines.delay
import java.util.Locale

@Composable
fun RemotePage(c: Connection) {
    val view = LocalView.current
    val window = LocalActivity.current?.window
    val full = c.shown == Tool.PICTURE
    DisposableEffect(Unit) { view.keepScreenOn = true; onDispose { view.keepScreenOn = false } }
    DisposableEffect(full, c.shown) {
        val bars = window?.let { WindowCompat.getInsetsController(it, view) }
        val light = bars?.isAppearanceLightStatusBars ?: false
        bars?.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        if (full) bars?.hide(WindowInsetsCompat.Type.systemBars())
        if (c.shown == Tool.TERMINAL) { bars?.isAppearanceLightStatusBars = false; bars?.isAppearanceLightNavigationBars = false }
        onDispose {
            bars?.show(WindowInsetsCompat.Type.systemBars())
            bars?.isAppearanceLightStatusBars = light
            bars?.isAppearanceLightNavigationBars = light
        }
    }
    Box(Modifier.fillMaxSize().background(Color.Black)) {
        val l = c.live
        if (l != null) key(l) { SessionPage(c, l) } else { BackHandler { router.leave() }; Notice(c, null) }
    }
}

@Composable
private fun BoxScope.SessionPage(c: Connection, l: Live) {
    val s = l.session
    var figures by remember { mutableStateOf(auto.on) }
    var asking by remember { mutableStateOf(false) }
    var menu by remember { mutableStateOf(false) }
    var left by remember { mutableLongStateOf(0L) }

    fun show(t: Tool) {
        s.keyboard = false
        c.shown = t
        s.cover(t != Tool.PICTURE)
    }
    fun end() { if (l.files.busy) asking = true else router.leave() }
    /** A tool's end: to the picture, or away when it was opened by itself. */
    fun back() { if (s.picture) show(Tool.PICTURE) else end() }

    LaunchedEffect(s.hostName, s.state) { if (s.state == RemoteState.LIVE) c.reached() }
    LaunchedEffect(figures) { while (figures || auto.on) { delay(1000); s.measure(); auto.second(s) } }
    DisposableEffect(Unit) { auto.start(s); val end = watchNetwork { s.networkChanged() }; onDispose { end() } }
    LifecycleEventEffect(Lifecycle.Event.ON_STOP) { left = SystemClock.elapsedRealtime(); s.away() }
    LifecycleEventEffect(Lifecycle.Event.ON_START) { if (left != 0L) { s.back((SystemClock.elapsedRealtime() - left) / 1000.0); left = 0 } }

    if (s.picture) RemoteScreen(s, Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.displayCutout.only(WindowInsetsSides.Horizontal)))
    when (c.shown) {
        Tool.PICTURE -> {
            BackHandler { menu = true }
            Row(Modifier.align(Alignment.TopEnd).windowInsetsPadding(WindowInsets.displayCutout).padding(2.dp), Arrangement.spacedBy(8.dp)) {
                if (figures) Figures(s)
                Box {
                    // (the whole of it is the button: what misses it is a finger on the screen)
                    Box(Modifier.size(56.dp, 48.dp).clickable { menu = true }.testTag("menu"), Alignment.Center) {
                        Box(Modifier.size(42.dp, 32.dp).background(Color.Black.copy(alpha = 0.45f), CircleShape), Alignment.Center) { Icon(Icons.Filled.MoreHoriz, w(R.string.menu), tint = Color.White) }
                    }
                    Menu(menu, s, { menu = false }, { figures = !figures }, ::show, ::end)
                }
            }
        }
        Tool.FILES -> FilesPage(l.files, s, c.name, ::back)
        Tool.TERMINAL -> TerminalPage(l.terminals, s, c.name, ::back)
    }
    if (s.state != RemoteState.LIVE || c.shown == Tool.PICTURE && !s.seen) { BackHandler { end() }; Notice(c, s, ::end) }
    if (asking) Ask(w(R.string.tasks_going), w(R.string.tasks_going_d), w(R.string.disconnect), leave = { asking = false }) { router.leave() }
}

@Composable
private fun Menu(open: Boolean, s: RemoteSession, close: () -> Unit, figures: () -> Unit, show: (Tool) -> Unit, end: () -> Unit) {
    var quality by remember(open) { mutableStateOf(false) }
    val activity = LocalActivity.current
    DropdownMenu(open, close) {
        @Composable fun item(text: String, icon: ImageVector?, tag: String = "", bad: Boolean = false, on: Boolean = false, tap: () -> Unit) = Item(text, icon, tag, bad = bad, on = on) { close(); tap() }
        if (quality) {
            for ((q, t) in listOf(Yr.Q_SMOOTH to R.string.q_smooth, Yr.Q_SHARP to R.string.q_sharp, Yr.Q_ORIGINAL to R.string.q_original))
                item(w(t), if (s.quality == q) Icons.Filled.Check else null, on = true) { s.quality = q }
            return@DropdownMenu
        }
        item(w(R.string.keyboard), Icons.Outlined.Keyboard, "menu-keyboard") { s.keyboard = !s.keyboard }
        item(w(if (s.direct) R.string.touch_pad else R.string.touch_direct), if (s.direct) Icons.Outlined.Mouse else Icons.Outlined.TouchApp) { s.direct = !s.direct }
        item(w(R.string.whole), Icons.Outlined.ZoomOutMap) { s.zoom(1f) }
        item(w(R.string.send_clip), Icons.Outlined.ContentPaste) { activity?.let { s.paste(it) } }
        if (s.sas) item(w(R.string.sas), Icons.Outlined.KeyboardCommandKey) { s.sendSAS() }
        HorizontalDivider()
        item(w(R.string.open_files), Icons.Outlined.Folder, "menu-files") { show(Tool.FILES) }
        item(w(R.string.open_term), Icons.Outlined.Terminal, "menu-terminal") { show(Tool.TERMINAL) }
        HorizontalDivider()
        if (s.displays > 1) for (i in 0 until s.displays) item(w(R.string.display_n, "${i + 1}"), if (i == s.display) Icons.Filled.Check else Icons.Outlined.DesktopWindows, on = i == s.display) { s.showDisplay(i) }
        Item(w(R.string.quality), Icons.Outlined.HighQuality) { quality = true }
        item(w(R.string.mute), if (s.muted) Icons.AutoMirrored.Outlined.VolumeOff else Icons.AutoMirrored.Outlined.VolumeUp, on = s.muted) { s.muted = !s.muted }
        item(w(R.string.figures), Icons.Outlined.QueryStats, tap = figures)
        if (s.state == RemoteState.LIVE && s.seen && !s.canControl) Note(w(R.string.view_only))
        item(w(R.string.disconnect), Icons.Filled.Close, "menu-disconnect", bad = true, tap = end)
    }
}

@Composable
private fun Figures(s: RemoteSession) {
    val f = s.figures
    fun ms(v: Double) = String.format(Locale.ROOT, "%.1f", v)
    Text("${f.width}×${f.height}  ${Math.round(f.fps)} fps  ${f.kbps.toInt()} kbit/s\nRTT ${f.rtt}  dec ${ms(f.decode)}  show ${ms(f.show)}  input ${ms(f.input)} ms",
        Modifier.background(Color.Black.copy(alpha = 0.55f), RoundedCornerShape(6.dp)).padding(6.dp), Color.White, fontSize = 11.sp, fontFamily = FontFamily.Monospace, lineHeight = 14.sp)
}

/** While there is no picture: what is waited for, or why it ended and what can be done. */
@Composable
private fun Notice(c: Connection, s: RemoteSession?, leave: () -> Unit = { router.leave() }) {
    val state = s?.state ?: RemoteState.CLOSED
    val over = state == RemoteState.REFUSED || state == RemoteState.CLOSED
    val why = s?.why ?: c.error
    var password by remember { mutableStateOf("") }
    var remember by remember { mutableStateOf(false) }
    var late by remember { mutableStateOf(false) }
    LaunchedEffect(state) { late = false; delay(12_000); late = true }
    val go = { if (why == "password") c.start(password, remember) else c.start() }
    val title = when (state) {
        RemoteState.CONNECTING, RemoteState.LIVE -> if (c.wasLive) R.string.reconnecting else R.string.connecting
        RemoteState.ASKING -> R.string.asking
        RemoteState.REFUSED -> if (why == "refused") R.string.refused else R.string.failed
        RemoteState.CLOSED -> if (c.wasLive) R.string.ended else R.string.failed
    }
    val detail = when {
        over -> why.takeIf { it.isNotEmpty() }?.let { whyText(it) }
        state == RemoteState.ASKING -> w(R.string.asking_d)
        else -> if (late) w(R.string.late) else null
    }
    Box(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing).imePadding(), Alignment.Center) {
        Look(dark = true) {
            Surface(Modifier.padding(24.dp).widthIn(max = 380.dp), RoundedCornerShape(18.dp), Color(0xF01E2023), Color.White) {
                Column(Modifier.padding(24.dp), Arrangement.spacedBy(14.dp), Alignment.CenterHorizontally) {
                    if (!over) CircularProgressIndicator()
                    Text(w(title, c.name), Modifier.testTag("notice"), style = MaterialTheme.typography.titleMedium, textAlign = TextAlign.Center)
                    if (detail != null) Text(detail, color = Color.White.copy(alpha = 0.75f), style = MaterialTheme.typography.bodySmall, textAlign = TextAlign.Center)
                    if (over && why == "password") {
                        Field(password, w(R.string.password), "ask-password", secret = true, action = ImeAction.Go, done = { if (password.isNotEmpty()) go() }) { password = it }
                        Check(w(R.string.remember), remember) { remember = it }
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                        OutlinedButton(leave, Modifier.testTag("back")) { Text(w(R.string.back)) }
                        if (over) OutlinedButton(go, Modifier.testTag("again"), enabled = why != "password" || password.isNotEmpty()) { Text(w(if (why == "password") R.string.connect else R.string.again)) }
                    }
                }
            }
        }
    }
}

/** A refusal's reason as the host gave it, in words; the engine's own as it is. */
fun whyText(why: String): String {
    if (why.startsWith("capture: ")) return w(R.string.why_capture, why.drop(9))
    return w(when (why) {
        "password" -> R.string.why_password
        "refused" -> R.string.why_refused
        "screen" -> R.string.why_screen
        "locked" -> R.string.why_locked
        "update" -> R.string.why_update
        "impostor" -> R.string.why_impostor
        "codec" -> R.string.why_codec
        "encoder" -> R.string.why_encoder
        "hello" -> R.string.why_hello
        "the host ended it" -> R.string.why_ended
        "bad messages" -> R.string.why_bad
        else -> return why
    })
}

/** The way out of the phone is another one: Wi-Fi to cellular, a VPN up or down. Gives back what ends the watch. */
private fun watchNetwork(changed: () -> Unit): () -> Unit {
    val m = app.getSystemService(ConnectivityManager::class.java)
    var last: Network? = null
    val c = object : ConnectivityManager.NetworkCallback() {
        override fun onAvailable(n: Network) { if (last != null && last != n) changed(); last = n }
    }
    m.registerDefaultNetworkCallback(c, Handler(Looper.getMainLooper()))
    return { m.unregisterNetworkCallback(c) }
}
