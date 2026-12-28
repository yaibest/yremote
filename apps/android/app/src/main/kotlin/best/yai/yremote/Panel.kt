// What can be done to the computer looked at: in the lower half of a phone held upright (the picture stays in sight above
// it), at the right of a wide screen.
package best.yai.yremote

import androidx.activity.compose.LocalActivity
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.VolumeOff
import androidx.compose.material.icons.automirrored.outlined.VolumeUp
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.outlined.CloseFullscreen
import androidx.compose.material.icons.outlined.ContentPaste
import androidx.compose.material.icons.outlined.DesktopWindows
import androidx.compose.material.icons.outlined.ExpandCircleDown
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material.icons.outlined.Keyboard
import androidx.compose.material.icons.outlined.KeyboardCommandKey
import androidx.compose.material.icons.outlined.OpenInFull
import androidx.compose.material.icons.outlined.Pending
import androidx.compose.material.icons.outlined.QueryStats
import androidx.compose.material.icons.outlined.ScreenRotation
import androidx.compose.material.icons.outlined.Terminal
import androidx.compose.material.icons.outlined.TouchApp
import androidx.compose.material.icons.outlined.UnfoldMore
import androidx.compose.material.icons.outlined.ViewQuilt
import androidx.compose.material.icons.outlined.Visibility
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.RemoteSession
import best.yai.yremote.screen.RemoteSize
import kotlinx.coroutines.delay

/** What the panel and the bar ask of the page. */
class Deeds(val name: String, val tall: Boolean, val figures: Boolean, val flipFigures: () -> Unit,
            val turn: (() -> Unit)?,            // a phone: it has two ways to be held
            val tool: (Tool) -> Unit, val end: () -> Unit, val close: () -> Unit)

private val round = RoundedCornerShape(12.dp)

@Composable
fun Panel(s: RemoteSession, d: Deeds, modifier: Modifier = Modifier) = Look(dark = true) {
    // (pointerInput: a touch between its buttons is not one on the screen under it)
    Column(modifier.background(Color(0xFF1C1C1E), RoundedCornerShape(18.dp)).pointerInput(Unit) {}.testTag("panel")) {
        Row(Modifier.padding(start = 16.dp, end = 12.dp, top = 10.dp, bottom = 8.dp), Arrangement.spacedBy(10.dp), Alignment.CenterVertically) {
            Text(d.name, Modifier.weight(1f), Color.White, fontWeight = FontWeight.SemiBold, fontSize = 15.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Row(Modifier.clip(CircleShape).background(Color(0xFFD93A32)).clickable(onClick = d.end).padding(horizontal = 12.dp, vertical = 7.dp).testTag("disconnect"), Arrangement.spacedBy(5.dp), Alignment.CenterVertically) {
                Icon(Icons.Filled.Close, null, Modifier.size(16.dp), Color.White)
                Text(w(R.string.disconnect), color = Color.White, fontSize = 14.sp, fontWeight = FontWeight.Medium)
            }
        }
        Column(Modifier.weight(1f, fill = false).verticalScroll(rememberScrollState()).padding(start = 12.dp, end = 12.dp, bottom = 14.dp), Arrangement.spacedBy(12.dp)) {
            Tiles(s, d)
            if (s.acts) { if (!d.tall || !habits.direct) Touch(d.tall); Keys() }
            Picture(s)
        }
    }
}

// MARK: the tiles

private class Tile(val text: String, val icon: ImageVector, val on: Boolean = false, val tap: () -> Unit)

@Composable
private fun Tiles(s: RemoteSession, d: Deeds) {
    val activity = LocalActivity.current
    var sent by remember { mutableStateOf(false) }
    LaunchedEffect(sent) { if (sent) { delay(1200); sent = false } }
    val l = buildList {
        if (s.acts && !d.tall) {
            add(Tile(w(R.string.keyboard), Icons.Outlined.Keyboard, s.keyboard) { s.keyboard = !s.keyboard; d.close() })
            add(Tile(w(R.string.all_windows), Icons.Outlined.ViewQuilt) { s.windows(); d.close() })
            add(Tile(w(R.string.show_desktop), Icons.Outlined.DesktopWindows) { s.desktop(); d.close() })
        }
        if (d.turn != null) add(Tile(w(R.string.rotate), Icons.Outlined.ScreenRotation, tap = d.turn))
        add(Tile(w(if (s.zoomed) R.string.whole else R.string.larger), if (s.zoomed) Icons.Outlined.CloseFullscreen else Icons.Outlined.OpenInFull) { s.zoom(if (s.zoomed) 1f else 2f) })
        add(Tile(w(R.string.sound), if (s.muted) Icons.AutoMirrored.Outlined.VolumeOff else Icons.AutoMirrored.Outlined.VolumeUp, !s.muted) { s.muted = !s.muted })
        if (s.canControl) add(Tile(w(R.string.look_only), Icons.Outlined.Visibility, s.lookOnly) { s.keyboard = false; s.lookOnly = !s.lookOnly })
        if (s.acts) {
            add(Tile(w(R.string.send_clip), if (sent) Icons.Filled.Check else Icons.Outlined.ContentPaste) { activity?.let { s.paste(it) }; sent = true })
            if (s.sas) add(Tile(w(R.string.sas), Icons.Outlined.KeyboardCommandKey) { s.sendSAS() })
        }
        add(Tile(w(R.string.open_files), Icons.Outlined.Folder) { d.tool(Tool.FILES) })
        add(Tile(w(R.string.open_term), Icons.Outlined.Terminal) { d.tool(Tool.TERMINAL) })
        add(Tile(w(R.string.figures), Icons.Outlined.QueryStats, d.figures, d.flipFigures))
    }
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val n = maxOf(3, ((maxWidth.value + 8) / 82).toInt())
        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            for (row in l.chunked(n)) Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                for (t in row) Tile(t, Modifier.weight(1f))
                repeat(n - row.size) { Spacer(Modifier.weight(1f)) }
            }
        }
    }
}

@Composable
private fun Tile(t: Tile, modifier: Modifier) {
    Column(modifier.heightIn(min = 66.dp).clip(round).background(if (t.on) Color(0xFF2F6BE0) else Color(0xFF333336)).clickable(onClick = t.tap).semantics { selected = t.on }.padding(4.dp),
        Arrangement.spacedBy(4.dp, Alignment.CenterVertically), Alignment.CenterHorizontally) {
        Icon(t.icon, null, Modifier.size(22.dp), Color.White)
        Text(t.text, color = Color.White, fontSize = 11.sp, lineHeight = 13.sp, textAlign = TextAlign.Center, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

// MARK: the rows

@Composable
private fun Group(content: @Composable ColumnScope.() -> Unit) = Column(Modifier.fillMaxWidth().background(Color(0xFF29292C), round).padding(horizontal = 12.dp, vertical = 10.dp), Arrangement.spacedBy(8.dp), content = content)

@Composable
private fun Line(text: String, note: String? = null, end: @Composable () -> Unit) =
    Row(Modifier.fillMaxWidth().heightIn(min = 36.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(text, color = Color.White, fontSize = 14.sp)
            if (note != null) Text(note, color = MaterialTheme.colorScheme.onSurfaceVariant, fontSize = 12.sp, lineHeight = 15.sp)
        }
        end()
    }

@Composable
private fun <T> Choice(of: List<Pair<T, String>>, now: T, pick: (T) -> Unit) = SingleChoiceSegmentedButtonRow(Modifier.fillMaxWidth()) {
    for ((i, o) in of.withIndex()) SegmentedButton(o.first == now, { pick(o.first) }, SegmentedButtonDefaults.itemShape(i, of.size), icon = {}) { Text(o.second, maxLines = 1, overflow = TextOverflow.Ellipsis, fontSize = 13.sp) }
}

/** What is chosen now, and the others when it is touched. */
@Composable
private fun Pick(now: String, tag: String, items: @Composable (close: () -> Unit) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        Row(Modifier.clip(CircleShape).clickable { open = true }.padding(horizontal = 8.dp, vertical = 8.dp).testTag(tag), Arrangement.spacedBy(2.dp), Alignment.CenterVertically) {
            Text(now, color = MaterialTheme.colorScheme.primary, fontSize = 14.sp, maxLines = 1)
            Icon(Icons.Outlined.UnfoldMore, null, Modifier.size(16.dp), MaterialTheme.colorScheme.primary)
        }
        DropdownMenu(open, { open = false }) { items { open = false } }
    }
}

@Composable
private fun Touch(tall: Boolean) = Group {
    // (upright the bar has it: the pad there or put away)
    if (!tall) Choice(listOf(false to w(R.string.touch_pad), true to w(R.string.touch_direct)), habits.direct) { habits.direct = it }
    if (!habits.direct) {
        Line(w(R.string.speed)) { Slider(habits.speed, { habits.speed = it }, Modifier.widthIn(max = 180.dp).semantics { contentDescription = w(R.string.speed) }, valueRange = Yr.SPEED_MIN..Yr.SPEED_MAX) }
        Line(w(R.string.mouse_keys)) { Switch(if (tall) habits.keysTall else habits.keysWide, { if (tall) habits.keysTall = it else habits.keysWide = it }, Modifier.testTag("mouse-keys")) }
    }
}

@Composable
private fun Keys() = Group {
    val maps = listOf(Yr.KM_AUTO to w(R.string.km_auto), Yr.KM_CTRL_CMD to w(R.string.km_ctrl_cmd), Yr.KM_ALT_CMD to w(R.string.km_alt_cmd), Yr.KM_PHYSICAL to w(R.string.km_physical))
    Line(w(R.string.key_map)) {
        Pick(maps.firstOrNull { it.first == habits.keymap }?.second ?: "", "key-map") { close ->
            for ((k, t) in maps) Item(t, if (k == habits.keymap) Icons.Filled.Check else null, on = true) { close(); habits.keymap = k }
        }
    }
    Line(w(R.string.typing), w(R.string.typing_d)) { Switch(habits.typing, { habits.typing = it }, Modifier.testTag("typing")) }
}

@Composable
private fun Picture(s: RemoteSession) = Group {
    Choice(listOf(Yr.Q_SMOOTH to w(R.string.q_smooth), Yr.Q_SHARP to w(R.string.q_sharp), Yr.Q_ORIGINAL to w(R.string.q_original)), s.quality) { s.quality = it }
    if (s.displays > 1) Line(w(R.string.display)) {
        Pick(w(R.string.display_n, "${s.display + 1}"), "display") { close ->
            for (i in 0 until s.displays) Item(w(R.string.display_n, "${i + 1}"), if (i == s.display) Icons.Filled.Check else null, on = true) { close(); s.showDisplay(i) }
        }
    }
    val z = if (s.modes && s.acts) s.sizes() else null
    if (z != null) Line(w(R.string.resolution)) {
        fun text(m: RemoteSize) = "${m.w} × ${m.h}"
        Pick(text(z.now), "resolution") { close ->
            @Composable fun size(t: String, on: Boolean, m: RemoteSize?) = Item(t, if (on) Icons.Filled.Check else null, on = true) { close(); s.size(m) }
            size(w(R.string.res_own), z.now == z.own, null)
            z.fit?.let { size(w(R.string.res_fit, text(it)), z.now == it, it) }
            HorizontalDivider()
            for (m in z.all) size(text(m), z.now == m, m)
        }
    }
    if (s.seen && !s.canControl) Text(w(R.string.view_only), color = MaterialTheme.colorScheme.onSurfaceVariant, fontSize = 12.sp)
}

/** The five at the bottom of a phone held upright. */
@Composable
fun BottomBar(s: RemoteSession, panel: Boolean, set: (Boolean) -> Unit, modifier: Modifier = Modifier) = Box(modifier.fillMaxWidth(), Alignment.Center) {
    Row(Modifier.widthIn(max = 560.dp).fillMaxHeight()) {
        @Composable fun item(text: Int, icon: ImageVector, tag: String, on: Boolean = false, tap: () -> Unit) =
            Column(Modifier.weight(1f).fillMaxHeight().clip(round).clickable(onClick = tap).testTag(tag), Arrangement.spacedBy(3.dp, Alignment.CenterVertically), Alignment.CenterHorizontally) {
                val c = if (on) Color(0xFF7FA9F5) else Color.White
                Icon(icon, null, Modifier.size(23.dp), c)
                Text(w(text), color = c, fontSize = 11.sp, lineHeight = 13.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        if (s.acts) {
            item(R.string.all_windows, Icons.Outlined.ViewQuilt, "bar-windows") { s.windows() }
            item(R.string.show_desktop, Icons.Outlined.DesktopWindows, "bar-desktop") { s.desktop() }
            // (the pad, or its room to the picture; from the panel first the pad again)
            item(R.string.touch_pad, Icons.Outlined.TouchApp, "bar-pad", !habits.direct && !panel) { if (!panel || habits.direct) habits.direct = !habits.direct; set(false) }
            item(R.string.keyboard, Icons.Outlined.Keyboard, "bar-keyboard") { set(false); s.keyboard = true }
        }
        item(R.string.menu, if (panel) Icons.Outlined.ExpandCircleDown else Icons.Outlined.Pending, "menu", panel) { set(!panel) }
    }
}
