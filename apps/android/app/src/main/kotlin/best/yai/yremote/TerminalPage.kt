// Terminals on the other computer (libyremote viewer/termc.h): termlib parses and draws, the engine carries the bytes and
// brings the same shell back after a broken connection. Above the keyboard the same bar as over the picture.
package best.yai.yremote

import android.content.ClipboardManager
import android.os.Looper
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.ArrowDropDown
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.outlined.ContentPaste
import androidx.compose.material.icons.outlined.Keyboard
import androidx.compose.material.icons.outlined.Terminal
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import best.yai.yremote.engine.Engine
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.KeyBar
import best.yai.yremote.screen.RemoteSession
import best.yai.yremote.screen.RemoteState
import org.connectbot.terminal.ModifierManager
import org.connectbot.terminal.Terminal
import org.connectbot.terminal.TerminalEmulatorFactory
import org.connectbot.terminal.VTermKey

private val BACK = Color(0xFF0D0D0D)
private val FRONT = Color(0xFFDBDBDB)

class RemoteTerminals(val session: RemoteSession) {
    val all = mutableStateListOf<Term>()
    var term by mutableStateOf<Term?>(null)               // the one shown
    var locked by mutableStateOf(false); private set
    private var count = 0

    fun open() {
        if (all.size >= Yr.TERMS_MAX) return
        term = Term(++count, session).also { all += it }
    }
    fun close(t: Term) {
        t.end()
        all -= t
        if (term === t) term = all.lastOrNull()
    }
    fun close() { for (t in all) t.emulator.close() }

    fun event(kind: Int, id: Int, why: Int, status: Int, lost: Boolean, locked: Boolean, data: ByteArray?) {
        if (kind == Yr.TV_SHELLS) { this.locked = locked; return }
        val t = if (id == 0) return else all.firstOrNull { it.id == id } ?: return
        when (kind) {
            Yr.TV_OPENED -> if (lost) t.clean()          // (what comes is its last bytes: from an empty screen)
            Yr.TV_BYTES -> if (data != null) {
                t.emulator.writeInput(data, 0, data.size)
                Engine.termAck(session.h, id, data.size)
            }
            Yr.TV_EXIT -> { t.id = 0; t.over = w(R.string.term_ended, "$status") }
            Yr.TV_FAILED -> { t.id = 0; t.over = w(when (why) {
                Yr.TS_MANY -> R.string.term_many
                Yr.TS_GONE -> R.string.term_gone
                Yr.TS_LOCKED -> R.string.term_locked
                Yr.TC_DENIED -> R.string.term_not_granted
                Yr.TC_BUSY -> R.string.fs_busy
                Yr.TC_UNAVAILABLE -> R.string.fs_unavailable
                else -> R.string.term_no_start
            }) }
        }
    }
}

/** One terminal: it lives, shown or not, so nothing it prints is missed. The bar's Ctrl, Alt and Shift hold for the next
 *  key, whichever keyboard it comes from (termlib asks for them). */
class Term(val n: Int, private val session: RemoteSession) : ModifierManager {
    var id = 0
    var over by mutableStateOf<String?>(null)
    var mods by mutableIntStateOf(0)                      // a bit each from HID usage 0xE0
    private var asked = false
    val emulator = TerminalEmulatorFactory.create(Looper.getMainLooper(), 24, 80, FRONT, BACK, onKeyboardInput = { type(it) }, onResize = { d ->
        if (!asked) begin(d.columns, d.rows) else if (id != 0 && session.h != 0L) Engine.termSize(session.h, id, d.columns, d.rows)
    })

    init { clean() }

    /** An empty screen; the cursor steady (a blinking one keeps the phone drawing) unless a program asks for another. */
    fun clean() { "\u001bc\u001b[2 q".toByteArray().let { emulator.writeInput(it, 0, it.size) } }

    /** Its place on the screen is known: the shell starts at that size. */
    fun begin(cols: Int = emulator.dimensions.columns, rows: Int = emulator.dimensions.rows) {
        if (session.h == 0L) return
        asked = true
        id = Engine.termOpen(session.h, cols, rows)
        if (id == 0) over = w(R.string.term_many)
    }
    /** Laid out at the size it was made with: no resize comes. */
    fun laid() { if (!asked) begin() }
    fun again() { over = null; clean(); begin() }
    fun end() {
        if (id != 0 && session.h != 0L) Engine.termClose(session.h, id)
        id = 0
        emulator.close()
    }
    private fun type(b: ByteArray) { if (id != 0 && session.h != 0L && b.isNotEmpty()) Engine.termType(session.h, id, b) }

    /** The bar's: a modifier down for the next key, or a key as this terminal writes it (libvterm knows its modes). */
    fun bar(usage: Int) {
        if (usage >= 0xe0) { mods = mods xor (1 shl (usage - 0xe0)); return }
        val k = when (usage) {
            0x29 -> VTermKey.ESCAPE
            0x2b -> VTermKey.TAB
            0x4a -> VTermKey.HOME
            0x4b -> VTermKey.PAGEUP
            0x4c -> VTermKey.DEL
            0x4d -> VTermKey.END
            0x4e -> VTermKey.PAGEDOWN
            0x4f -> VTermKey.RIGHT
            0x50 -> VTermKey.LEFT
            0x51 -> VTermKey.DOWN
            0x52 -> VTermKey.UP
            in 0x3a..0x45 -> VTermKey.FUNCTION_1 + usage - 0x3a
            else -> return
        }
        emulator.dispatchKey((if (isShiftActive()) 1 else 0) or (if (isAltActive()) 2 else 0) or (if (isCtrlActive()) 4 else 0), k)
        mods = 0
    }
    override fun isCtrlActive() = mods and 0x11 != 0
    override fun isShiftActive() = mods and 0x22 != 0
    override fun isAltActive() = mods and 0x44 != 0
    override fun clearTransients() { mods = 0 }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun TerminalPage(terms: RemoteTerminals, s: RemoteSession, name: String, close: () -> Unit) {
    var menu by remember { mutableStateOf(false) }
    var paste by remember { mutableStateOf<String?>(null) }
    val focus = remember { FocusRequester() }
    val keyboard = LocalSoftwareKeyboardController.current
    val t = terms.term
    BackHandler(onBack = close)
    LaunchedEffect(s.terminals) { if (s.terminals && terms.all.isEmpty()) terms.open() }
    // more lines than one may run as they are pasted: asked first
    val paster = {
        val c = app.getSystemService(ClipboardManager::class.java).primaryClip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(app)?.toString() ?: ""
        if (c.contains('\n') || c.contains('\r')) paste = c else if (c.isNotEmpty()) terms.term?.emulator?.pasteText(c)
        Unit
    }

    Look(dark = true) {
        Scaffold(containerColor = BACK, contentWindowInsets = WindowInsets.safeDrawing, topBar = {
            TopAppBar({
                Box {
                    Row(Modifier.clickable { menu = true }.testTag("term-switch").padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                        Column {
                            Text(if (t == null) w(R.string.term) else w(R.string.term_n, "${t.n}"), style = MaterialTheme.typography.titleMedium)
                            Text(name, maxLines = 1, overflow = TextOverflow.Ellipsis, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.labelSmall)
                        }
                        Icon(Icons.Filled.ArrowDropDown, null)
                    }
                    DropdownMenu(menu, { menu = false }) {
                        for (x in terms.all) Item(w(R.string.term_n, "${x.n}"), if (x === t) Icons.Filled.Check else null, on = true) { menu = false; terms.term = x }
                        if (terms.all.isNotEmpty()) HorizontalDivider()
                        Item(w(R.string.term_new), Icons.Filled.Add, "term-new", s.terminals && terms.all.size < Yr.TERMS_MAX) { menu = false; terms.open() }
                        if (t != null) Item(w(R.string.term_close), Icons.Filled.Close, "term-close", bad = true) { menu = false; terms.close(t); if (terms.all.isEmpty()) close() }
                    }
                }
            }, actions = {
                if (t != null) {
                    IconButton(paster) { Icon(Icons.Outlined.ContentPaste, w(R.string.paste)) }
                    IconButton({ focus.requestFocus(); keyboard?.show() }) { Icon(Icons.Outlined.Keyboard, w(R.string.keyboard)) }
                }
                TextButton(close, Modifier.testTag("close-tool")) { Text(w(R.string.done)) }
            }, colors = TopAppBarDefaults.topAppBarColors(containerColor = Color(0xFF17181A)))
        }) { pad ->
            Column(Modifier.padding(pad).fillMaxSize()) {
                if (terms.locked) Text(w(R.string.term_locked), Modifier.fillMaxWidth().background(Color(0x40FFCC00)).padding(8.dp), Color.White, style = MaterialTheme.typography.bodySmall)
                Box(Modifier.weight(1f).fillMaxWidth(), Alignment.Center) {
                    if (s.state == RemoteState.LIVE && !s.terminals) Empty(Icons.Outlined.Terminal, w(R.string.term_not_granted), text = w(R.string.not_granted_d))
                    else if (t == null) CircularProgressIndicator()
                    else key(t) {
                        LaunchedEffect(Unit) { kotlinx.coroutines.delay(600); t.laid() }
                        Terminal(t.emulator, Modifier.fillMaxSize().padding(horizontal = 4.dp).testTag("terminal"), backgroundColor = BACK, foregroundColor = FRONT, keyboardEnabled = true,
                            showSoftKeyboard = true, focusRequester = focus, modifierManager = t, onHyperlinkClick = { if (it.startsWith("https://") || it.startsWith("http://")) browse(it) },
                            onPasteRequest = paster)
                        t.over?.let { o ->
                            Surface(Modifier.align(Alignment.BottomCenter).padding(16.dp), RoundedCornerShape(14.dp), Color(0xF02A2C30)) {
                                Column(Modifier.padding(14.dp), Arrangement.spacedBy(10.dp), Alignment.CenterHorizontally) {
                                    Text(o, style = MaterialTheme.typography.bodySmall)
                                    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                                        OutlinedButton({ t.again() }) { Text(w(R.string.again)) }
                                        OutlinedButton({ terms.close(t) }) { Text(w(R.string.term_close)) }
                                    }
                                }
                            }
                        }
                    }
                }
                if (t != null) KeyBar(t.mods, true, hide = { keyboard?.hide() }) { t.bar(it.usage) }
            }
        }
        paste?.let { p -> Ask(w(R.string.term_paste_ask, "${p.trim('\n', '\r').lines().size}"), w(R.string.term_paste_d), w(R.string.paste), leave = { paste = null }) { t?.emulator?.pasteText(p) } }
    }
}
