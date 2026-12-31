// The first page: the saved computers, the recent ones, the account's others (libyremote proto/home.h says which and in
// what order). On a phone one tap goes there and a row's "more" opens its page; where there is room the list is at the left
// and the chosen one's page beside it.
package best.yai.yremote

import android.content.ClipData
import android.content.ClipboardManager
import android.text.format.DateUtils
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.QrCodeScanner
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.outlined.ContentCopy
import androidx.compose.material.icons.outlined.DeleteOutline
import androidx.compose.material.icons.outlined.DesktopMac
import androidx.compose.material.icons.outlined.DesktopWindows
import androidx.compose.material.icons.outlined.Edit
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material.icons.outlined.KeyOff
import androidx.compose.material.icons.outlined.Monitor
import androidx.compose.material.icons.outlined.Star
import androidx.compose.material.icons.outlined.StarBorder
import androidx.compose.material.icons.outlined.Terminal
import androidx.compose.material3.Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.VerticalDivider
import androidx.compose.material3.pulltorefresh.PullToRefreshBox
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import best.yai.yremote.engine.Yr
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

@Composable
fun HomePage(state: LazyListState) = BoxWithConstraints(Modifier.fillMaxSize()) {
    var renaming by remember { mutableStateOf<Computer?>(null) }
    val rename = { c: Computer -> renaming = c }
    val chosen = router.chosen?.let { book.computer(it) }
    if (maxWidth >= 720.dp) Row {
        val shown = chosen ?: book.computers.filter { it.last > 0 }.maxByOrNull { it.last } ?: book.computers.firstOrNull()
        Box(Modifier.width(360.dp)) { ListPage(state, true, shown, rename) }
        VerticalDivider()
        Box(Modifier.weight(1f).fillMaxHeight()) { if (shown != null) key(shown.target) { ComputerPage(shown, null, rename) } }
    } else if (chosen != null) {
        BackHandler { router.chosen = null }
        ComputerPage(chosen, { router.chosen = null }, rename)
    } else ListPage(state, false, null, rename)
    renaming?.let { c ->
        var note by remember(c) { mutableStateOf(if (c.name == c.sub) "" else c.name) }
        Ask(w(R.string.rename), w(R.string.rename_d), w(R.string.save), leave = { renaming = null }, extra = {
            OutlinedTextField(note, { note = it }, placeholder = { Text(c.sub) }, singleLine = true)
        }) { book.rename(c.target, note.trim()) }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ListPage(state: LazyListState, wide: Boolean, chosen: Computer?, rename: (Computer) -> Unit) {
    var find by rememberSaveable { mutableStateOf("") }
    var pulling by remember { mutableStateOf(false) }
    val scope = rememberCoroutineScope()
    val new = { router.page = Router.Page.New("", Tool.PICTURE) }

    Page("YRemote", null, {
        IconButton({ router.page = Router.Page.Scan }, Modifier.testTag("scan")) { Icon(Icons.Filled.QrCodeScanner, w(R.string.scan)) }
        IconButton(new, Modifier.testTag("new")) { Icon(Icons.Filled.Add, w(R.string.new_connection)) }
        IconButton({ router.page = Router.Page.Settings }, Modifier.testTag("settings")) { Icon(Icons.Filled.Settings, w(R.string.settings)) }
    }) { pad ->
        if (book.computers.isEmpty()) Box(Modifier.padding(pad).fillMaxSize().verticalScroll(rememberScrollState()), Alignment.Center) {
            Empty(Icons.Outlined.DesktopWindows, w(R.string.home_empty), text = w(R.string.home_empty_d)) {
                Button({ router.page = Router.Page.Scan }) { Text(w(R.string.scan)) }
                TextButton(new) { Text(w(R.string.new_connection)) }
                if (book.account.number == 0L) TextButton({ router.page = Router.Page.Settings }) { Text(w(R.string.home_login)) }
            }
        } else PullToRefreshBox(pulling, { pulling = true; book.refresh(); scope.launch { delay(800); pulling = false } }, Modifier.padding(pad).fillMaxSize()) {
            val q = find.trim()
            val shown = book.computers.filter { q.isEmpty() || it.name.contains(q, true) || it.target.contains(q.replace(" ", "")) }
            LazyColumn(Modifier.fillMaxSize(), state) {
                item {
                    OutlinedTextField(find, { find = it }, Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp), placeholder = { Text(w(R.string.search), maxLines = 1) },
                        leadingIcon = { Icon(Icons.Filled.Search, null) }, singleLine = true, shape = CircleShape)
                }
                for ((g, title) in listOf(0 to R.string.grp_saved, 1 to R.string.grp_recent, 2 to R.string.grp_account)) {
                    val of = shown.filter { it.group == g }
                    if (of.isEmpty()) continue
                    item(key = "h$g") { Header(w(title)) }
                    items(of, { it.target }) { Row(it, wide, it == chosen) { rename(it) } }
                }
                if (shown.isEmpty()) item { Empty(Icons.Filled.Search, w(R.string.no_match)) }
                if (book.more) item { Note(w(R.string.devices_more)) }
            }
        }
    }
}

/** By the system it said when it was last reached: which is the Mac and which is not, at a glance. */
val Computer.icon get() = when (os) { Yr.OS_MAC -> Icons.Outlined.DesktopMac; Yr.OS_WINDOWS, Yr.OS_LINUX -> Icons.Outlined.DesktopWindows; else -> Icons.Outlined.Monitor }

/** When it was last connected to, as a line says it. */
private fun since(ms: Long): String {
    val now = System.currentTimeMillis()
    return if (now - ms < DateUtils.MINUTE_IN_MILLIS) w(R.string.last_now)
        else w(R.string.last_at, DateUtils.getRelativeTimeSpanString(ms, now, DateUtils.MINUTE_IN_MILLIS).toString())
}

@Composable
fun Online(c: Computer, color: Color = MaterialTheme.colorScheme.onSurfaceVariant) = Row(horizontalArrangement = Arrangement.spacedBy(5.dp), verticalAlignment = Alignment.CenterVertically) {
    Box(Modifier.size(7.dp).background(if (c.online == BookEngine.ON_YES) Color(0xFF34A853) else MaterialTheme.colorScheme.outline, CircleShape))
    Text(w(if (c.online == BookEngine.ON_YES) R.string.st_online else R.string.st_offline), color = color, style = MaterialTheme.typography.bodySmall)
}

/** A tap goes there and "more" is its page; beside its page (wide): a tap shows that. Held: the short ways. */
@Composable
private fun Row(c: Computer, wide: Boolean, on: Boolean, rename: () -> Unit) {
    var menu by remember { mutableStateOf(false) }
    val off = c.online == BookEngine.ON_NO
    val scheme = MaterialTheme.colorScheme
    val quiet = if (on) scheme.onSecondaryContainer else scheme.onSurfaceVariant
    Row(Modifier.fillMaxWidth().then(if (on) Modifier.padding(horizontal = 8.dp).clip(RoundedCornerShape(14.dp)).background(MaterialTheme.colorScheme.secondaryContainer) else Modifier)
        .combinedClickable(onLongClick = { menu = true }) { if (wide) router.chosen = c.target else router.open(c) }.testTag("computer-${c.target}")
        .padding(start = if (on) 8.dp else 16.dp, top = 8.dp, bottom = 8.dp, end = if (wide) 16.dp else 0.dp), Arrangement.spacedBy(14.dp), Alignment.CenterVertically) {
        Icon(c.icon, null, tint = if (on) quiet else if (off) scheme.outline else scheme.primary)
        Column(Modifier.weight(1f)) {
            Text(c.name, maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodyLarge, color = if (on || off) quiet else scheme.onSurface)
            val last = if (c.last > 0) since(c.last * 1000) else null
            Text(listOfNotNull(c.sub.takeIf { it != c.name }, last).joinToString(" · "), maxLines = 1, overflow = TextOverflow.Ellipsis,
                color = quiet, style = MaterialTheme.typography.bodySmall)
        }
        if (c.online != 0) Online(c, quiet)
        Box {
            if (!wide) IconButton({ router.chosen = c.target }, Modifier.testTag("more-${c.target}")) { Icon(Icons.Filled.MoreVert, w(R.string.more)) }
            DropdownMenu(menu, { menu = false }) {
                @Composable fun item(text: Int, icon: ImageVector, bad: Boolean = false, tap: () -> Unit) = Item(w(text), icon, bad = bad) { menu = false; tap() }
                item(R.string.open_files, Icons.Outlined.Folder) { router.open(c, Tool.FILES) }
                item(R.string.open_term, Icons.Outlined.Terminal) { router.open(c, Tool.TERMINAL) }
                HorizontalDivider()
                Keep(c, rename) { text, icon, bad, tap -> item(text, icon, bad, tap) }
            }
        }
    }
}

/** What is done with the entry itself: in the row's menu and on its page. */
@Composable
fun Keep(c: Computer, rename: () -> Unit, item: @Composable (text: Int, icon: ImageVector, bad: Boolean, tap: () -> Unit) -> Unit) {
    var creds by remember(c.target) { mutableStateOf(book.secrets.has(c.target)) }
    item(if (c.saved) R.string.star_remove else R.string.star_add, if (c.saved) Icons.Outlined.Star else Icons.Outlined.StarBorder, false) { if (!book.save(c, !c.saved)) router.say = w(R.string.cards_full) }
    item(R.string.rename, Icons.Outlined.Edit, false, rename)
    item(R.string.copy_target, Icons.Outlined.ContentCopy, false) { app.getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("YRemote", c.target)) }
    if (creds) item(R.string.forget_creds, Icons.Outlined.KeyOff, false) { book.secrets.forget(c.target); creds = false }
    if (c.group != 2) item(R.string.forget, Icons.Outlined.DeleteOutline, true) { if (router.chosen == c.target) router.chosen = null; book.forget(c.target) }
}
