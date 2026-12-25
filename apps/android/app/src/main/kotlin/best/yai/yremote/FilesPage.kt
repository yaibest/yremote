// The other computer's folders on a phone's screen: gone into one by one, things picked and brought here, or sent there.
package best.yai.yremote

import android.Manifest
import android.content.ActivityNotFoundException
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.text.format.DateUtils
import android.text.format.Formatter
import android.webkit.MimeTypeMap
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.InsertDriveFile
import androidx.compose.material.icons.automirrored.outlined.OpenInNew
import androidx.compose.material.icons.filled.ArrowDownward
import androidx.compose.material.icons.filled.ArrowUpward
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Folder
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.Pause
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.outlined.Checklist
import androidx.compose.material.icons.outlined.CreateNewFolder
import androidx.compose.material.icons.outlined.DeleteOutline
import androidx.compose.material.icons.outlined.Description
import androidx.compose.material.icons.outlined.DesktopWindows
import androidx.compose.material.icons.outlined.Download
import androidx.compose.material.icons.outlined.Edit
import androidx.compose.material.icons.outlined.ErrorOutline
import androidx.compose.material.icons.outlined.FolderOff
import androidx.compose.material.icons.outlined.FolderOpen
import androidx.compose.material.icons.outlined.FolderZip
import androidx.compose.material.icons.outlined.Home
import androidx.compose.material.icons.outlined.Image
import androidx.compose.material.icons.outlined.Movie
import androidx.compose.material.icons.outlined.Photo
import androidx.compose.material.icons.outlined.Refresh
import androidx.compose.material.icons.outlined.Share
import androidx.compose.material.icons.outlined.Storage
import androidx.compose.material.icons.outlined.SwapVert
import androidx.compose.material.icons.outlined.UploadFile
import androidx.compose.material.icons.outlined.Visibility
import androidx.compose.material3.Badge
import androidx.compose.material3.BadgedBox
import androidx.compose.material3.BottomAppBar
import androidx.compose.material3.Checkbox
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.pulltorefresh.PullToRefreshBox
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.core.content.FileProvider
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.RemoteSession
import best.yai.yremote.screen.RemoteState
import best.yai.yremote.screen.quietly
import java.io.File

fun bytes(n: Long): String = Formatter.formatFileSize(app, n)

@Composable
fun FilesPage(files: RemoteFiles, s: RemoteSession, name: String, close: () -> Unit) {
    var transfers by remember { mutableStateOf(false) }
    val back = { if (files.path.isEmpty()) close() else files.path.removeAt(files.path.lastIndex); Unit }
    val kept = rememberSaveableStateHolder()                     // (where each folder was scrolled to)
    BackHandler(onBack = back)
    LaunchedEffect(s.state, s.files) { if (s.state == RemoteState.LIVE && s.files) files.again() }

    val bar: @Composable () -> Unit = {
        val n = files.moving.count { it.going }
        IconButton({ transfers = true }, Modifier.testTag("transfers")) {
            BadgedBox({ if (n > 0) Badge { Text("$n") } }) { Icon(Icons.Outlined.SwapVert, w(R.string.transfers)) }
        }
        TextButton(close, Modifier.testTag("close-tool")) { Text(w(R.string.done)) }
    }
    val dir = files.path.lastOrNull()
    if (s.state == RemoteState.LIVE && !s.files) Page(name, null, { bar() }) { Box(Modifier.padding(it).fillMaxSize(), Alignment.Center) { Empty(Icons.Outlined.FolderOff, w(R.string.files_not_granted), text = w(R.string.not_granted_d)) } }
    else if (dir == null) Page(name, null, { bar() }) { Box(Modifier.padding(it).fillMaxSize()) { Places(files) } }
    else kept.SaveableStateProvider(dir) { key(dir) { FolderView(files, dir, back, bar) } }
    if (transfers) Transfers(files) { transfers = false }
    if (files.said.isNotEmpty()) Ask(files.said, leave = { files.said = "" })
}

@Composable
private fun Places(files: RemoteFiles) {
    if (files.places.isEmpty()) Box(Modifier.fillMaxSize(), Alignment.Center) {
        if (files.placesStatus != 0) Empty(Icons.Outlined.ErrorOutline, fsWhy(files.placesStatus)) { OutlinedButton({ files.loadPlaces() }) { Text(w(R.string.retry)) } }
        else CircularProgressIndicator()
    }
    val (disks, near) = files.places.partition { it.kind == Yr.PLACE_DISK }
    LazyColumn(Modifier.fillMaxSize()) {
        for ((title, l) in listOf(R.string.places to near, R.string.disks to disks)) {
            if (l.isEmpty()) continue
            item { Header(w(title)) }
            items(l) { p ->
                Line(Modifier.clickable { files.path += p.path }.testTag("place-${p.kind}").padding(vertical = 6.dp)) {
                    Icon(when (p.kind) {
                        Yr.PLACE_HOME -> Icons.Outlined.Home
                        Yr.PLACE_DESKTOP -> Icons.Outlined.DesktopWindows
                        Yr.PLACE_DOCUMENTS -> Icons.Outlined.Description
                        Yr.PLACE_DOWNLOADS -> Icons.Outlined.Download
                        else -> Icons.Outlined.Storage
                    }, null, tint = MaterialTheme.colorScheme.primary)
                    Column {
                        Text(title(p))
                        if (p.kind == Yr.PLACE_DISK && p.size > 0) Text(w(R.string.room, bytes(p.room)), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
                    }
                }
            }
        }
    }
}
private fun title(p: RemotePlace) = when (p.kind) {
    Yr.PLACE_HOME -> w(R.string.place_home)
    Yr.PLACE_DESKTOP -> w(R.string.place_desktop)
    Yr.PLACE_DOCUMENTS -> w(R.string.place_documents)
    Yr.PLACE_DOWNLOADS -> w(R.string.place_downloads)
    else -> p.name.ifEmpty { p.path }
}

private val prefs by lazy { app.getSharedPreferences("app", 0) }
private var hiddenToo by mutableStateOf(prefs.getBoolean("hidden-files", false))

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun FolderView(files: RemoteFiles, dir: String, back: () -> Unit, bar: @Composable () -> Unit) {
    val folder = files.folders[dir] ?: RemoteFolder()
    val shown = remember(folder.entries, hiddenToo) { folder.entries.filter { hiddenToo || !it.hidden } }
    var picking by remember { mutableStateOf(false) }
    val picked = remember { mutableStateListOf<String>() }
    var renaming by remember { mutableStateOf<String?>(null) }       // "": a new folder
    var trash by remember { mutableStateOf(listOf<String>()) }
    var menu by remember { mutableStateOf(false) }
    var pulling by remember { mutableStateOf(false) }
    val list = rememberLazyListState()
    fun stop() { picking = false; picked.clear() }
    LaunchedEffect(Unit) { files.load(dir) }
    LaunchedEffect(folder.loading) { if (!folder.loading) pulling = false }
    BackHandler(picking) { stop() }

    val fromFiles = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { files.upload(it, dir) }
    val fromPhotos = rememberLauncherForActivityResult(ActivityResultContracts.PickMultipleVisualMedia(100)) { files.upload(it, dir) }
    var wanted by remember { mutableStateOf(listOf<String>()) }      // (Android 10 and before ask for the Download folder)
    val folderAsk = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { if (it) files.download(dir, wanted) else files.said = w(R.string.fs_denied) }
    fun download(names: List<String>) {
        val p = Manifest.permission.WRITE_EXTERNAL_STORAGE
        if (Build.VERSION.SDK_INT <= 29 && ContextCompat.checkSelfPermission(app, p) != PackageManager.PERMISSION_GRANTED) { wanted = names; folderAsk.launch(p) }
        else files.download(dir, names)
    }

    val title = if (picking) w(R.string.select_n, "${picked.size}") else files.places.firstOrNull { it.path == dir }?.let { title(it) } ?: RemoteFiles.base(dir)
    Page(title, if (picking) ({ stop() }) else back, {
        Box {
            IconButton({ menu = true }, Modifier.testTag("folder-menu")) { Icon(Icons.Filled.MoreVert, w(R.string.menu)) }
            DropdownMenu(menu, { menu = false }) {
                @Composable fun item(t: Int, icon: ImageVector, tag: String = "", on: Boolean = false, tap: () -> Unit) = Item(w(t), icon, tag, on = on) { menu = false; tap() }
                Header(w(R.string.upload))
                item(R.string.upload_files, Icons.Outlined.UploadFile, "upload-files") { quietly { fromFiles.launch(arrayOf("*/*")) } }
                item(R.string.upload_photos, Icons.Outlined.Photo) { quietly { fromPhotos.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageAndVideo)) } }
                HorizontalDivider()
                item(R.string.new_folder, Icons.Outlined.CreateNewFolder, "new-folder") { renaming = "" }
                item(R.string.select, Icons.Outlined.Checklist) { picking = true }
                item(R.string.hidden, Icons.Outlined.Visibility, on = hiddenToo) { hiddenToo = !hiddenToo; prefs.edit().putBoolean("hidden-files", hiddenToo).apply() }
                item(R.string.reload, Icons.Outlined.Refresh) { files.load(dir) }
            }
        }
        bar()
    }, bottom = {
        if (picking) BottomAppBar {
            val names = shown.map { it.name }.filter { it in picked }
            TextButton({ download(names); stop() }, enabled = picked.isNotEmpty()) { Icon(Icons.Outlined.Download, null); Text(w(R.string.download), Modifier.padding(start = 6.dp)) }
            TextButton({ trash = names }, enabled = picked.isNotEmpty()) { Icon(Icons.Outlined.DeleteOutline, null); Text(w(R.string.trash), Modifier.padding(start = 6.dp)) }
        }
    }) { pad ->
        Column(Modifier.padding(pad).fillMaxSize()) {
            if (files.copying > 0) LinearProgressIndicator(Modifier.fillMaxWidth())
            PullToRefreshBox(pulling, { pulling = true; files.load(dir) }, Modifier.fillMaxSize()) {
                LazyColumn(Modifier.fillMaxSize(), list) {
                    items(shown, { it.name }) { e ->
                        Entry(e, if (picking) e.name in picked else null, open = { files.path += RemoteFiles.join(dir, e.name) },
                            pick = { if (!picked.remove(e.name)) picked += e.name }, download = { download(listOf(e.name)) }, rename = { renaming = e.name }, trash = { trash = listOf(e.name) })
                    }
                    if (folder.left > 0) item { Note(w(R.string.left_out, "${folder.left}")) }
                }
                if (shown.isEmpty()) Box(Modifier.fillMaxSize(), Alignment.Center) {
                    if (folder.status != 0) Empty(Icons.Outlined.ErrorOutline, fsWhy(folder.status)) { OutlinedButton({ files.load(dir) }) { Text(w(R.string.retry)) } }
                    else if (folder.loading) CircularProgressIndicator() else Empty(Icons.Outlined.FolderOpen, w(R.string.folder_empty))
                }
            }
        }
    }
    renaming?.let { old ->
        var word by remember(old) { mutableStateOf(old) }
        val focus = remember { FocusRequester() }
        LaunchedEffect(Unit) { focus.requestFocus() }
        Ask(w(if (old.isEmpty()) R.string.new_folder else R.string.rename), yes = w(R.string.ok), leave = { renaming = null }, extra = {
            OutlinedTextField(word, { word = it }, Modifier.focusRequester(focus).testTag("name"), label = { Text(w(R.string.name)) }, singleLine = true)
        }) {
            val n = word.trim()
            if (n.isNotEmpty() && n != old) { if (old.isEmpty()) files.newFolder(dir, n) else files.rename(dir, old, n) }
        }
    }
    if (trash.isNotEmpty()) Ask(w(R.string.trash_ask, "${trash.size}"), yes = w(R.string.trash), leave = { trash = emptyList() }) { files.trash(dir, trash); stop() }
}

/** on: picked or not while things are being picked, else null */
@Composable
private fun Entry(e: RemoteEntry, on: Boolean?, open: () -> Unit, pick: () -> Unit, download: () -> Unit, rename: () -> Unit, trash: () -> Unit) {
    var menu by remember { mutableStateOf(false) }
    Box {
        Line(Modifier.combinedClickable(enabled = e.usable, onLongClick = { if (on == null) menu = true }) { if (on != null) pick() else if (e.folder) open() else menu = true }
            .testTag("entry-${e.name}").padding(vertical = 3.dp)) {
            if (on != null) Checkbox(on, null)
            Icon(if (e.folder) Icons.Filled.Folder else icon(e.name), null, tint = if (e.folder) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.outline)
            Column(Modifier.weight(1f)) {
                Text(e.name, maxLines = 1, overflow = TextOverflow.MiddleEllipsis, color = if (e.usable) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.outline)
                val date = if (e.date > 0) DateUtils.formatDateTime(app, e.date * 1000, DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_SHOW_YEAR or DateUtils.FORMAT_SHOW_TIME or DateUtils.FORMAT_ABBREV_ALL) else null
                Text(listOfNotNull(if (e.folder) null else bytes(e.size), date).joinToString(" · "), maxLines = 1, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
            }
            if (e.link) Icon(Icons.AutoMirrored.Outlined.OpenInNew, null, tint = MaterialTheme.colorScheme.outline)
        }
        DropdownMenu(menu, { menu = false }) {
            Item(w(R.string.download), Icons.Outlined.Download, "download") { menu = false; download() }
            Item(w(R.string.rename), Icons.Outlined.Edit) { menu = false; rename() }
            Item(w(R.string.trash), Icons.Outlined.DeleteOutline, bad = true) { menu = false; trash() }
        }
    }
}

private fun mime(name: String) = MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substringAfterLast('.', "").lowercase())
private fun icon(name: String): ImageVector {
    val t = mime(name) ?: ""
    return when {
        t.startsWith("image/") -> Icons.Outlined.Image
        t.startsWith("video/") || t.startsWith("audio/") -> Icons.Outlined.Movie
        t.startsWith("text/") || t == "application/pdf" -> Icons.Outlined.Description
        "zip" in t || "compressed" in t || "tar" in t -> Icons.Outlined.FolderZip
        else -> Icons.AutoMirrored.Outlined.InsertDriveFile
    }
}

/** A downloaded file in the app it is for, or sent on. */
private fun hand(f: File, how: String): Boolean {
    val u = runCatching { FileProvider.getUriForFile(app, "${app.packageName}.files", f) }.getOrNull() ?: return false
    val t = mime(f.name) ?: "application/octet-stream"
    val i = if (how == Intent.ACTION_SEND) Intent.createChooser(Intent(how).setType(t).putExtra(Intent.EXTRA_STREAM, u).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION), null)
        else Intent(how).setDataAndType(u, t)
    return try { app.startActivity(i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)); true } catch (_: ActivityNotFoundException) { false }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun Transfers(files: RemoteFiles, close: () -> Unit) {
    ModalBottomSheet(close, sheetState = rememberModalBottomSheetState()) {
        Column(Modifier.ids().navigationBarsPadding()) {      // (a window of its own)
            Row(Modifier.fillMaxWidth().padding(start = 16.dp, end = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                Text(w(R.string.transfers), Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
                if (files.moving.any { !it.going }) TextButton({ files.forgetEnded() }) { Text(w(R.string.transfers_clear)) }
                TextButton(close, Modifier.testTag("transfers-done")) { Text(w(R.string.done)) }
            }
            if (files.moving.isEmpty()) Empty(Icons.Outlined.SwapVert, w(R.string.transfers_empty), text = w(R.string.transfers_where_android))
            else LazyColumn {
                items(files.moving, { it.id }) { Moved(files, it) }
                item { Note(w(R.string.transfers_where_android)) }
            }
        }
    }
}

@Composable
private fun Moved(files: RemoteFiles, m: Moving) {
    Column(Modifier.fillMaxWidth().padding(start = 16.dp, end = 6.dp, top = 6.dp, bottom = 6.dp)) {
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(if (m.out) Icons.Filled.ArrowUpward else Icons.Filled.ArrowDownward, null, tint = MaterialTheme.colorScheme.outline)
            Text(if (m.sources > 1) "${m.name} +${m.sources - 1}" else m.name, Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.MiddleEllipsis)
            if (m.going) {
                val held = m.held and Yr.HELD_USER != 0
                IconButton({ files.pause(m, !held) }) { Icon(if (held) Icons.Filled.PlayArrow else Icons.Filled.Pause, w(if (held) R.string.resume else R.string.pause)) }
                IconButton({ files.stop(m) }) { Icon(Icons.Filled.Close, w(R.string.cancel)) }
            } else remember(m) { m.file }?.let { f ->
                IconButton({ if (!hand(f, Intent.ACTION_VIEW)) hand(f, Intent.ACTION_SEND) }) { Icon(Icons.AutoMirrored.Outlined.OpenInNew, w(R.string.show)) }
                IconButton({ hand(f, Intent.ACTION_SEND) }) { Icon(Icons.Outlined.Share, w(R.string.share)) }
            }
        }
        if (m.going) LinearProgressIndicator({ if (m.all > 0) (m.bytes.toFloat() / m.all).coerceAtMost(1f) else 0f }, Modifier.fillMaxWidth().padding(end = 10.dp, top = 4.dp, bottom = 4.dp))
        Text(detail(m), Modifier.testTag("transfer-state"), if (m.state == Yr.TK_FAILED || m.failed > 0) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
        if (m.state == Yr.TK_ASK) {
            Text(w(R.string.tk_ask, "${m.conflicts}"), Modifier.padding(top = 4.dp), style = MaterialTheme.typography.bodySmall)
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                for ((t, how) in listOf(R.string.tk_over to Yr.TA_OVER, R.string.tk_both to Yr.TA_BOTH, R.string.tk_skip to Yr.TA_SKIP)) OutlinedButton({ files.answer(m, how) }) { Text(w(t)) }
            }
        }
    }
}
private fun detail(m: Moving): String {
    val size = if (m.all > 0) "${bytes(m.bytes)} / ${bytes(m.all)}" else bytes(m.bytes)
    return when (m.state) {
        Yr.TK_WAITING -> w(R.string.tk_waiting)
        Yr.TK_PAUSED -> if (m.held and Yr.HELD_LOCKED != 0) w(R.string.tk_locked) else "${w(R.string.tk_paused)} · $size"
        Yr.TK_LOST -> "${w(R.string.tk_lost)} · $size"
        Yr.TK_DONE -> if (m.failed > 0) w(R.string.tk_some_failed, "${m.failed}") else "${w(R.string.tk_done)} · $size"
        Yr.TK_STOPPED -> w(R.string.tk_stopped)
        Yr.TK_FAILED -> w(R.string.tk_failed, taskWhy(m.why))
        else -> if (m.rate > 0) "$size · ${bytes(m.rate)}/s" else size
    }
}
