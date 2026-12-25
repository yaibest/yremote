// The first page: the saved computers, the recent ones, the account's others (libyremote proto/home.h says which and in
// what order); one tap goes there.
package best.yai.yremote

import android.content.ClipData
import android.content.ClipboardManager
import android.text.format.DateUtils
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.QrCodeScanner
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.outlined.ContentCopy
import androidx.compose.material.icons.outlined.DeleteOutline
import androidx.compose.material.icons.outlined.DesktopWindows
import androidx.compose.material.icons.outlined.Edit
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material.icons.outlined.KeyOff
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
import androidx.compose.material3.pulltorefresh.PullToRefreshBox
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import best.yai.yremote.engine.Yr
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HomePage(state: LazyListState) {
    var find by rememberSaveable { mutableStateOf("") }
    var renaming by remember { mutableStateOf<Computer?>(null) }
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
                    items(of, { it.target }) { Row(it) { renaming = it } }
                }
                if (shown.isEmpty()) item { Empty(Icons.Filled.Search, w(R.string.no_match)) }
                if (book.more) item { Note(w(R.string.devices_more)) }
            }
        }
    }
    renaming?.let { c ->
        var note by remember(c) { mutableStateOf(if (c.name == c.sub) "" else c.name) }
        Ask(w(R.string.rename), w(R.string.rename_d), w(R.string.save), leave = { renaming = null }, extra = {
            OutlinedTextField(note, { note = it }, placeholder = { Text(c.sub) }, singleLine = true)
        }) { book.rename(c.target, note.trim()) }
    }
}

/** When it was last connected to, as a line says it. */
@Composable
private fun since(ms: Long): String {
    val now = System.currentTimeMillis()
    return if (now - ms < DateUtils.MINUTE_IN_MILLIS) w(R.string.last_now)
        else w(R.string.last_at, DateUtils.getRelativeTimeSpanString(ms, now, DateUtils.MINUTE_IN_MILLIS).toString())
}

@Composable
private fun Row(c: Computer, rename: () -> Unit) {
    var menu by remember { mutableStateOf(false) }
    Row(Modifier.fillMaxWidth().combinedClickable(onLongClick = { menu = true }) { router.open(c) }.testTag("computer-${c.target}")
        .padding(start = 16.dp, top = 8.dp, bottom = 8.dp), Arrangement.spacedBy(14.dp), Alignment.CenterVertically) {
        Icon(Icons.Outlined.DesktopWindows, null, tint = if (c.online == Yr.ON_NO) MaterialTheme.colorScheme.outline else MaterialTheme.colorScheme.primary)
        Column(Modifier.weight(1f)) {
            Text(c.name, maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodyLarge)
            val last = if (c.last > 0) since(c.last * 1000) else null
            Text(listOfNotNull(c.sub.takeIf { it != c.name }, last).joinToString(" · "), maxLines = 1, overflow = TextOverflow.Ellipsis,
                color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
        }
        if (c.online != 0) Row(horizontalArrangement = Arrangement.spacedBy(5.dp), verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(7.dp).background(if (c.online == Yr.ON_YES) Color(0xFF34A853) else MaterialTheme.colorScheme.outline, CircleShape))
            Text(w(if (c.online == Yr.ON_YES) R.string.st_online else R.string.st_offline), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
        }
        Box {
            IconButton({ menu = true }, Modifier.testTag("more-${c.target}")) { Icon(Icons.Filled.MoreVert, w(R.string.menu)) }
            DropdownMenu(menu, { menu = false }) {
                @Composable fun item(text: Int, icon: androidx.compose.ui.graphics.vector.ImageVector, bad: Boolean = false, tap: () -> Unit) =
                    Item(w(text), icon, bad = bad) { menu = false; tap() }
                item(R.string.open_files, Icons.Outlined.Folder) { router.open(c, Tool.FILES) }
                item(R.string.open_term, Icons.Outlined.Terminal) { router.open(c, Tool.TERMINAL) }
                HorizontalDivider()
                item(if (c.saved) R.string.star_remove else R.string.star_add, if (c.saved) Icons.Outlined.Star else Icons.Outlined.StarBorder) {
                    if (!book.save(c, !c.saved)) router.say = w(R.string.cards_full)
                }
                item(R.string.rename, Icons.Outlined.Edit, tap = rename)
                item(R.string.copy_target, Icons.Outlined.ContentCopy) {
                    app.getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("YRemote", c.target))
                }
                HorizontalDivider()
                if (book.secrets.has(c.target)) item(R.string.forget_creds, Icons.Outlined.KeyOff) { book.secrets.forget(c.target) }
                if (c.group != 2) item(R.string.forget, Icons.Outlined.DeleteOutline, true) { book.forget(c.target) }
            }
        }
    }
}
