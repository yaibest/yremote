// What is shown, and what a tap, a scan or a link leads to: one decision for every way in (docs/design/mobile.md).
package best.yai.yremote

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.RemoteSession

enum class Tool { PICTURE, FILES, TERMINAL }

/** The session of one try, and its tools. */
class Live(val session: RemoteSession) {
    val files = remoteFiles(session)
    val terminals = RemoteTerminals(session).also { files.onTerminal = it::event }
    fun close() { session.close(); files.close(); terminals.close() }
}

/** One computer being gone to, and what was typed for it: kept until it ends, so that it can be tried again. */
class Connection(
    val target: String, name: String, secret: String = "", password: String = "", private val rememberKey: Boolean = false,
    private var rememberPassword: Boolean = false, val tool: Tool = Tool.PICTURE,
    val look: Boolean = false,                        // only watched, from the beginning
    private val sound: Boolean = true,
) {
    var live by mutableStateOf<Live?>(null); private set
    var error by mutableStateOf(""); private set
    var wasLive by mutableStateOf(false); private set
    var name by mutableStateOf(name); private set
    var shown by mutableStateOf(tool)                 // the picture, or a tool in front of it
    private val number = target.all { it.isDigit() }
    private var secret = if (secret.isEmpty() && !number) book.secrets.get(Secrets.Kind.KEY, target) else secret
    private var password = password.ifEmpty { book.secrets.get(Secrets.Kind.PASSWORD, target) }

    init { start() }

    fun start() {
        live?.close()
        error = ""
        live = try { Live(book.connect(target, secret, password, tool != Tool.PICTURE, sound)) }
            catch (e: IllegalStateException) { error = e.message ?: ""; null }
    }
    fun start(password: String, remember: Boolean) {
        this.password = password
        rememberPassword = remember
        start()
    }

    /** The first time it is live: what was typed was right. */
    fun reached() {
        val s = live?.session ?: return
        if (wasLive || s.hostName.isEmpty()) return
        wasLive = true
        name = book.computer(target)?.let { if (it.name == it.sub) s.hostName else it.name } ?: s.hostName
        if (rememberKey) book.secrets.put(Secrets.Kind.KEY, target, secret)
        if (rememberPassword) book.secrets.put(Secrets.Kind.PASSWORD, target, password)
        if (number) secret = ""            // (a code works once; the keys are pinned now)
        book.reached(target, s.hostName, s.os, s.path)
    }
    fun end() { live?.close(); live = null }
}

class Router {
    sealed interface Page {
        data class New(val target: String, val tool: Tool, val look: Boolean = false) : Page
        data object Scan : Page
        data object Settings : Page
        data object Licenses : Page
    }
    var page by mutableStateOf<Page?>(null)
    var connection by mutableStateOf<Connection?>(null)
    var offline by mutableStateOf<Computer?>(null)         // asked: try anyway?
    var platformAsk by mutableStateOf<Invite?>(null)       // asked: use its platform?
    var linkAsk by mutableStateOf<Invite?>(null)           // asked: a link wants a connection
    var say by mutableStateOf("")                          // a line to be read, with OK
    var waiting by mutableStateOf<Invite?>(null); private set      // its platform's config is coming
    var chosen by mutableStateOf<String?>(null)            // a target: the one whose own page is shown
    private var offlineTool = Tool.PICTURE
    private var offlineLook = false

    fun open(c: Computer, tool: Tool = Tool.PICTURE, look: Boolean = false, anyway: Boolean = false) {
        if (c.online == BookEngine.ON_NO && !anyway) {
            book.refresh()
            offlineTool = tool
            offlineLook = look
            offline = c
            return
        }
        if (c.number && book.platform.id.isEmpty()) { say = w(R.string.platform_need); page = Page.Settings; return }
        // (a key only when it is remembered; the first time a code, afterwards none)
        if (if (c.number) !c.paired else book.secrets.get(Secrets.Kind.KEY, c.target).isEmpty()) { page = Page.New(c.target, tool, look); return }
        go(Connection(c.target, c.name, tool = tool, look = look))
    }
    fun openAnyway() { offline?.let { offline = null; open(it, offlineTool, offlineLook, anyway = true) } }

    /** Scanned by the person, or a link they were asked about. */
    fun open(v: Invite) {
        if (v.platform.isNotEmpty() && v.platform != book.platform.id) {
            if (v.address.isEmpty()) say = w(R.string.platform_unknown) else platformAsk = v
            return
        }
        if (book.platform.id.isEmpty()) { say = w(R.string.platform_need); page = Page.Settings; return }
        val t = v.number.toString()
        go(Connection(t, book.computer(t)?.name ?: numberText(v.number), secret = v.code))
    }
    fun usePlatform(v: Invite) {
        waiting = v
        book.usePlatform(v.address, v.platform)
    }
    /** The book's platform changed or its fetch ended. */
    fun platformNews(p: Platform) {
        val v = waiting ?: return
        if (p.busy) return
        waiting = null
        if (p.id == v.platform) open(v) else say = platformWhy(p)
    }

    fun link(text: String) {
        val v = invite(text) ?: return
        if (connection == null) { page = null; linkAsk = v }
    }

    fun go(c: Connection) { page = null; connection = c }
    fun leave() { connection?.end(); connection = null }
}

fun platformWhy(p: Platform): String = when (p.why) {
    0 -> ""
    BookEngine.PFE_ADDRESS -> w(R.string.pf_address)
    BookEngine.PFE_NO_MODEL -> w(R.string.pf_model)
    BookEngine.BPE_ID -> w(R.string.pf_id)
    BookEngine.PFE_NET, BookEngine.PFE_HTTP -> w(R.string.pf_net, p.text)
    else -> w(R.string.pf_other)
}
