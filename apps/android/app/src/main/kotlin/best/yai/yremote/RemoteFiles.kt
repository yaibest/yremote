// The other computer's files and what is being moved (libyremote viewer.h yr_viewer_fs, _put, _get, session/tasks.h) for
// Compose. The rules (what goes where, what is asked, going on after a broken connection) are the engine's.
package best.yai.yremote

import android.icu.text.Collator
import android.icu.text.RuleBasedCollator
import android.media.MediaScannerConnection
import android.net.Uri
import android.os.Environment
import android.provider.OpenableColumns
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import best.yai.yremote.engine.Engine
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.RemoteSession
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.io.IOException
import java.util.UUID

data class RemoteEntry(val name: String, val folder: Boolean, val link: Boolean, val hidden: Boolean, val usable: Boolean, val size: Long, val date: Long)
data class RemotePlace(val path: String, val name: String, val kind: Int, val size: Long, val room: Long)
data class RemoteFolder(val entries: List<RemoteEntry> = emptyList(), val status: Int = 0, val loading: Boolean = true, val left: Int = 0)

data class Moving(val id: Int, val out: Boolean, val state: Int, val held: Int, val why: Int, val name: String, val dir: String, val sources: Int,
                  val bytes: Long, val all: Long, val failed: Int, val conflicts: Int, val rate: Long) {
    val going get() = state < Yr.TK_DONE
    /** What was downloaded, when it is one file and there. */
    val file: File? get() = if (out || state != Yr.TK_DONE || dir.isEmpty()) null else File(dir, name).takeIf { it.isFile }
}

class RemoteFiles(private val session: RemoteSession) {
    var places by mutableStateOf(listOf<RemotePlace>()); private set
    var placesStatus by mutableIntStateOf(0); private set
    val folders = mutableStateMapOf<String, RemoteFolder>()
    var moving by mutableStateOf(listOf<Moving>()); private set
    val path = mutableStateListOf<String>()               // the folders gone into, whole paths
    var said by mutableStateOf("")
    var copying by mutableIntStateOf(0); private set      // picked files on their way into this app, to be sent then

    private sealed interface Ask {
        data object Places : Ask
        data class Folder(val dir: String) : Ask
        data class Act(val dir: String, val name: String) : Ask
        data class Trash(val dir: String, val round: Round) : Ask
    }
    private class Round(var left: Int) { var failed = 0; var why = 0 }

    private val asks = HashMap<Int, Ask>()
    private val fresh = HashSet<Int>()                    // a listing whose first part has not come
    private val lent = HashMap<Int, File>()               // the copies made for a task, gone once it ends
    private val into = HashMap<Int, String>()             // uploads: the folder looked at again at the end
    private val listed = HashSet<Int>()                   // tasks the engine told of: one just given to it is not among its yet
    private val got = HashSet<Int>()                      // downloads the system's own list of files knows of
    private val scope = MainScope()

    init {
        session.sink = object : Engine.Sink {
            override fun files(json: ByteArray) = answer(json)
            override fun terminal(kind: Int, term: Int, why: Int, status: Int, lost: Boolean, locked: Boolean, data: ByteArray?) {
                onTerminal?.invoke(kind, term, why, status, lost, locked, data)
            }
        }
        session.onTasks = { look() }
        auto.folder?.let { path += it }
    }
    /** (the terminals' share of what comes) */
    var onTerminal: ((Int, Int, Int, Int, Boolean, Boolean, ByteArray?) -> Unit)? = null

    fun close() {
        scope.cancel()
        for (f in lent.values) f.deleteRecursively()
    }

    // MARK: looking around

    private fun fs(op: Int, path: String, arg: String? = null) = if (session.h == 0L) 0 else Engine.fs(session.h, op, path.toByteArray(), arg?.toByteArray())

    fun loadPlaces() {
        if (places.isNotEmpty() || session.h == 0L) return
        val r = fs(Yr.FS_PLACES, "")
        if (r != 0) asks[r] = Ask.Places else placesStatus = Yr.FS_BUSY
    }
    fun load(dir: String) {
        if (session.h == 0L) return
        val r = fs(Yr.FS_LIST, dir)
        val f = folders[dir] ?: RemoteFolder()
        folders[dir] = f.copy(loading = r != 0, status = if (r == 0) Yr.FS_BUSY else f.status)
        if (r != 0) { asks[r] = Ask.Folder(dir); fresh += r }
    }
    /** The connection is back: what is there now. */
    fun again() {
        asks.clear()
        fresh.clear()
        if (places.isEmpty()) loadPlaces()
        path.lastOrNull()?.let { load(it) }
        look()
    }

    private fun answer(json: ByteArray) {
        val r = o(json)
        val status = r.getInt("status")
        val req = r.getInt("req")
        val a = asks[req] ?: return
        if (status == Yr.FS_SLOW) return
        val more = r.getBoolean("more")
        if (!more) asks -= req
        val items = r.getJSONArray("items")
        when (a) {
            Ask.Places -> {
                places = List(items.length()) { i -> items.getJSONArray(i).let { RemotePlace(it.getString(0), it.getString(1), it.getInt(2), it.getLong(3), it.getLong(4)) } }
                placesStatus = status
            }
            is Ask.Folder -> {
                val f = folders[a.dir]?.takeIf { !fresh.remove(req) } ?: RemoteFolder()
                val l = f.entries + List(items.length()) { i ->
                    val e = items.getJSONArray(i)
                    val kind = e.getInt(1)
                    val flags = e.getInt(2)
                    RemoteEntry(e.getString(0), kind == Yr.FE_DIR || kind == Yr.FE_LINK && flags and Yr.FE_TODIR != 0, kind == Yr.FE_LINK,
                        flags and Yr.FE_HIDDEN != 0, flags and Yr.FE_BAD == 0, e.getLong(3), e.getLong(4))
                }
                folders[a.dir] = if (more) f.copy(entries = l, status = status)
                    else RemoteFolder(l.sortedWith(compareByDescending<RemoteEntry> { it.folder }.thenBy(order) { it.name }), status, false, f.left + r.getInt("left"))
            }
            is Ask.Act -> {
                if (status != 0) said = "${a.name}: ${fsWhy(status)}"
                load(a.dir)
            }
            is Ask.Trash -> trashed(a.round, a.dir, status)
        }
    }
    private fun trashed(t: Round, dir: String, status: Int) {
        t.left--
        if (status != 0) { t.failed++; t.why = status }
        if (t.left > 0) return
        if (t.failed > 0) said = w(R.string.trash_failed, t.failed.toString(), fsWhy(t.why))
        load(dir)
    }

    // MARK: working on them

    private fun act(op: Int, path: String, arg: String?, dir: String, name: String) {
        val r = fs(op, path, arg)
        if (r != 0) asks[r] = Ask.Act(dir, name) else said = fsWhy(Yr.FS_BUSY)
    }
    fun newFolder(dir: String, name: String) = act(Yr.FS_MKDIR, join(dir, name), null, dir, name)
    fun rename(dir: String, name: String, new: String) = act(Yr.FS_RENAME, join(dir, name), new, dir, name)
    fun trash(dir: String, names: List<String>) {
        if (names.isEmpty()) return
        val t = Round(names.size)
        scope.launch {                          // (the engine takes a few dozen requests at once: the rest wait here)
            for (n in names) {
                while (asks.size >= 32) delay(30)
                val r = fs(Yr.FS_TRASH, join(dir, n))
                if (r != 0) asks[r] = Ask.Trash(dir, t) else trashed(t, dir, Yr.FS_BUSY)
            }
        }
    }

    // MARK: moving them

    private fun move(out: Boolean, paths: List<String>, dir: String) =
        if (session.h == 0L) 0 else Engine.move(session.h, out, Array(paths.size) { paths[it].toByteArray() }, dir.toByteArray())

    fun download(dir: String, names: List<String>) {
        if (names.isEmpty()) return
        downloads.mkdirs()
        if (move(false, names.map { join(dir, it) }, downloads.path) == 0) said = w(R.string.files_full)
        look()
    }

    /** Picked in the system's own pages, where they have no path: copied here first, sent, and the copies gone after. */
    fun upload(uris: List<Uri>, dir: String) {
        if (uris.isEmpty()) return
        scope.launch {
            copying++
            val d = File(uploads, UUID.randomUUID().toString())
            val r = runCatching { withContext(Dispatchers.IO) { uris.mapIndexed { i, u -> copy(u, File(d, "$i")) { ensureActive() } } } }
            copying--
            val id = r.getOrNull()?.let { l -> move(true, l.map { it.path }, dir) } ?: 0
            if (id != 0) { lent[id] = d; into[id] = dir } else {
                launch(Dispatchers.IO) { d.deleteRecursively() }
                said = r.exceptionOrNull()?.let { if (uploads.usableSpace < 1 shl 20) w(R.string.fs_full) else it.message ?: w(R.string.fs_io) } ?: w(R.string.files_full)
            }
            look()
        }
    }
    private fun copy(u: Uri, d: File, going: () -> Unit): File {
        val name = app.contentResolver.query(u, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { if (it.moveToFirst()) it.getString(0) else null }
        val f = File(d, (name ?: u.lastPathSegment ?: "file").replace('/', '_').take(200))
        d.mkdirs()
        (app.contentResolver.openInputStream(u) ?: throw IOException(w(R.string.fs_noent))).use { i ->
            f.outputStream().use { o ->
                val b = ByteArray(1 shl 18)
                while (true) { val n = i.read(b); if (n < 0) break; o.write(b, 0, n); going() }
            }
        }
        return f
    }

    fun look() {
        if (session.h == 0L) return
        moving = o(Engine.tasks(session.h)).getJSONArray("list").map {
            Moving(it.getInt("id"), it.getBoolean("out"), it.getInt("state"), it.getInt("held"), it.getInt("why"), it.getString("name"), it.getString("dir"),
                it.getInt("sources"), it.getLong("bytes"), it.getLong("all"), it.getInt("failed"), it.getInt("conflicts"), it.getLong("rate"))
        }
        val going = moving.filter { it.going }.map { it.id }.toSet()
        listed += moving.map { it.id }
        for (id in lent.keys.filter { it in listed && it !in going }) lent.remove(id)?.let { d -> scope.launch(Dispatchers.IO) { d.deleteRecursively() } }
        for (id in into.keys.filter { it in listed && it !in going }) into.remove(id)?.let { if (it == path.lastOrNull()) load(it) }
        for (m in moving) if (!m.out && m.state == Yr.TK_DONE && got.add(m.id)) MediaScannerConnection.scanFile(app, arrayOf(File(m.dir, m.name).path), null, null)
    }
    val busy get() = moving.any { it.going } || copying > 0
    private fun task(what: Int, m: Moving?, arg: Int = 0) { if (session.h != 0L) Engine.taskDo(session.h, what, m?.id ?: 0, arg); look() }
    fun pause(m: Moving, on: Boolean) = task(if (on) 0 else 1, m)
    fun stop(m: Moving) = task(2, m)
    fun answer(m: Moving, how: Int) = task(3, m, how)
    fun forgetEnded() = task(4, null)

    companion object {
        val uploads get() = File(app.cacheDir, "uploads")
        val downloads get() = File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), "YRemote")
        private val order: Comparator<String> = Collator.getInstance().let { c -> (c as? RuleBasedCollator)?.numericCollation = true; Comparator { a, b -> c.compare(a, b) } }
        fun join(dir: String, name: String) = String(Engine.join(dir.toByteArray(), name.toByteArray()))
        fun base(path: String) = String(Engine.base(path.toByteArray()))
    }
}

fun fsWhy(s: Int): String = w(when (s) {
    Yr.FS_NOENT -> R.string.fs_noent
    Yr.FS_DENIED -> R.string.fs_denied
    Yr.FS_EXISTS -> R.string.fs_exists
    Yr.FS_LINK -> R.string.fs_link
    Yr.FS_KIND -> R.string.fs_kind
    Yr.FS_NAME -> R.string.fs_name
    Yr.FS_FULL -> R.string.fs_full
    Yr.FS_NOTRASH -> R.string.fs_notrash
    Yr.FS_BUSY -> R.string.fs_busy
    Yr.FS_LOCKED -> R.string.fs_locked
    Yr.FS_REFUSED -> R.string.fs_refused
    Yr.FS_SLOW -> R.string.fs_slow
    Yr.FS_UNAVAILABLE -> R.string.fs_unavailable
    Yr.FS_LOST -> R.string.fs_lost
    else -> R.string.fs_io
})
fun taskWhy(s: Int): String = w(when (s) {
    Yr.TW_REFUSED -> R.string.fs_refused
    Yr.TW_DENIED -> R.string.fs_denied
    Yr.TW_LINK -> R.string.fs_link
    Yr.TW_FULL -> R.string.fs_full
    Yr.TW_BAD -> R.string.tw_bad
    Yr.TW_NAME -> R.string.fs_name
    Yr.TW_KIND -> R.string.fs_kind
    Yr.TW_GONE -> R.string.fs_noent
    Yr.TW_CHANGED -> R.string.tw_changed
    Yr.TW_MANY -> R.string.tw_many
    else -> R.string.fs_io
})
