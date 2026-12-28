// The keyboard's three pages: this phone's own (an input method, with KeyBar), the shortcuts, a computer's keyboard drawn on
// the glass. Which keys lie where, what is written on them and what they do is the engine's (libyremote viewer/keypad.h).
package best.yai.yremote.screen

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.util.TypedValue
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.ViewGroup
import android.view.accessibility.AccessibilityNodeInfo
import android.widget.FrameLayout
import android.widget.TextView
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicText
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.KeyboardHide
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import best.yai.yremote.engine.Engine
import best.yai.yremote.engine.Yr
import androidx.compose.ui.graphics.Color as C

/** Which page the keyboard shows (RemoteSession.board). */
object BoardPage { const val TYPING = 0; const val SHORTCUTS = 1; const val KEYS = 2 }

/** The words on it, the app's: the three pages', what puts it away, the shortcuts' by their number (YR_SC_*). */
class BoardWords(val pages: List<String>, val hide: String, val shortcuts: List<String>)

/** Where the two drawn pages are (dp): so high, from so far above the lower edge; glass: what is under them is seen through. */
data class BoardAt(val height: Float, val bottom: Float, val glass: Boolean) { internal val tabs get() = if (glass) 34f else 40f }

private val blue = C(0xFF7FA9F5)

/** The pages' names in a row, and what puts the keyboard away. */
@Composable
internal fun Tabs(session: RemoteSession, words: BoardWords, modifier: Modifier) = Row(modifier.padding(start = 6.dp), verticalAlignment = Alignment.CenterVertically) {
    for ((i, n) in words.pages.withIndex()) {
        val on = i == session.board
        Box(Modifier.weight(1f).fillMaxHeight().clickable { session.board = i }.semantics { selected = on }.testTag("board-$i"), Alignment.Center) {
            BasicText(n, maxLines = 1, overflow = TextOverflow.Ellipsis, style = TextStyle(if (on) blue else C(0xB3FFFFFF), 14.sp, if (on) FontWeight.SemiBold else FontWeight.Normal))
        }
    }
    Box(Modifier.width(48.dp).fillMaxHeight().clickable { session.keyboard = false }.semantics { contentDescription = words.hide }.testTag("key-hide"), Alignment.Center) {
        Image(Icons.Outlined.KeyboardHide, null, colorFilter = ColorFilter.tint(C.White))
    }
}

/** All of them seen at once, in as few columns as leave a row a finger's height. */
@Composable
internal fun Shortcuts(session: RemoteSession, words: BoardWords, glass: Boolean, modifier: Modifier) = BoxWithConstraints(modifier.fillMaxSize().padding(start = 8.dp, end = 8.dp, top = 3.dp)) {
    val gap = 6f
    val n = words.shortcuts.size
    val all = n + if (session.sas) 1 else 0
    val wide = maxWidth.value
    val high = maxHeight.value
    fun rows(c: Int) = (all + c - 1) / c
    fun tall(c: Int) = high / rows(c) - gap
    var across = maxOf(3, (wide / 170).toInt())
    while (tall(across) < 38 && wide / (across + 1) >= 84) across++
    val back = C(0xFF333336).copy(alpha = if (glass) 0.75f else 1f)
    @Composable fun one(tag: String, name: String, keys: String?, tap: () -> Unit) =
        Column(Modifier.width(((wide + gap) / across - gap).dp).height(tall(across).coerceIn(1f, 60f).dp).clip(RoundedCornerShape(10.dp)).background(back).clickable(onClick = tap).testTag(tag).padding(horizontal = 4.dp),
            Arrangement.Center, Alignment.CenterHorizontally) {
            BasicText(name, maxLines = 1, overflow = TextOverflow.Ellipsis, style = TextStyle(C.White, 13.sp, textAlign = TextAlign.Center))
            if (keys != null) BasicText(keys, maxLines = 1, overflow = TextOverflow.Ellipsis, style = TextStyle(C(0x99FFFFFF), 11.sp, textAlign = TextAlign.Center))
        }
    Column(verticalArrangement = Arrangement.spacedBy(gap.dp)) {
        repeat(rows(across)) { r ->
            Row(horizontalArrangement = Arrangement.spacedBy(gap.dp)) {
                for (i in r * across until minOf(all, (r + 1) * across))
                    if (i < n) one("shortcut-$i", words.shortcuts[i], String(Engine.shortcutKeys(i, session.os))) { session.shortcut(i) }
                    else one("shortcut-sas", "Ctrl+Alt+Del", null) { session.sendSAS() }
            }
        }
    }
}

/** The drawn keyboard: a view in the screen's (as MouseKeysView), so that the system gives each key its own finger, and one
 *  on the picture beside. */
@SuppressLint("ViewConstructor")
internal class KeypadView(context: Context, private val session: RemoteSession) : ViewGroup(context) {
    private val d = resources.displayMetrics.density
    private var now: BoardAt? = null
    private var fixed = -1             // a wide one's page; -1: a phone held upright, its two
    private var page = -1
    private var rows = listOf<List<Pair<Cap?, Int>>>()
    private var mods = 0
    private var locked = 0
    private var os = -1

    init { isMotionEventSplittingEnabled = true }

    fun at(b: BoardAt?, wide: Float) {
        val f = if (wide < 600) -1 else if (wide < 1000) Yr.KP_WIDE else Yr.KP_FULL
        if (b == now && f == fixed) return
        val shown = b != null && now != null && b.glass == now?.glass && f == fixed
        now = b
        fixed = f
        visibility = if (b == null) GONE else VISIBLE
        if (b == null) { removeAllViews(); rows = listOf(); page = -1; return }       // (nothing stays held)
        layoutParams = FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, ((b.height - b.tabs + b.bottom) * d).toInt(), Gravity.BOTTOM)
        setPadding((5 * d).toInt(), 0, (5 * d).toInt(), ((b.bottom + 4) * d).toInt())
        setBackgroundColor(if (b.glass) 0x59171717 else 0xFF171717.toInt())
        if (!shown) turn(if (f < 0) Yr.KP_MAIN else f)
    }
    private fun turn(p: Int) {
        page = p
        removeAllViews()
        rows = List(Yr.KP_ROWS) { r ->
            val v = Engine.padRow(p, r)
            List(v.size / 2) { i -> (if (v[2 * i] == Yr.KP_GAP) null else Cap(v[2 * i]).also { addView(it) }) to v[2 * i + 1] }
        }
        paint()
    }
    fun looks(m: Int, l: Int, o: Int) {
        if (m == mods && l == locked && o == os) return
        mods = m; locked = l; os = o
        paint()
    }
    private fun paint() {
        val shift = mods and 0x22 != 0               // (YR_HID_MODS_SHIFT)
        for (c in rows.flatten()) c.first?.let {
            val bit = if (it.usage >= 0xe0) 1 shl (it.usage - 0xe0) else 0
            it.look(String(Engine.padLabel(it.usage, shift, page, maxOf(os, 0))), mods and bit != 0, locked and bit != 0)
        }
    }
    override fun onMeasure(w: Int, h: Int) = setMeasuredDimension(MeasureSpec.getSize(w), MeasureSpec.getSize(h))
    override fun onLayout(changed: Boolean, l: Int, t: Int, r: Int, b: Int) {
        val w = width - paddingLeft - paddingRight
        val h = (height - paddingTop - paddingBottom).toFloat() / maxOf(1, rows.size)
        for ((i, row) in rows.withIndex()) {
            val all = row.sumOf { it.second }
            var x = 0
            for ((c, part) in row) {       // (all of the room is the key's: none is missed between two)
                val a = paddingLeft + w * x / all
                x += part
                val z = paddingLeft + w * x / all
                val top = (paddingTop + i * h).toInt()
                val low = (paddingTop + (i + 1) * h).toInt()
                c?.measure(MeasureSpec.makeMeasureSpec(z - a, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(low - top, MeasureSpec.EXACTLY))
                c?.layout(a, top, z, low)
            }
        }
    }
    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(e: MotionEvent) = true       // (between the keys: not the picture's)

    private inner class Cap(val usage: Int) : TextView(context) {
        private val glass = now?.glass == true
        private val types = usage in 0x04..0x38 && usage !in 0x28..0x2b
        private val face = GradientDrawable().apply { cornerRadius = 7 * d }
        private var on = false
        private var down = false
            set(v) {
                if (field == v) return
                field = v
                color()
                if (usage != Yr.KP_FLIP) session.padKey(usage, v) else if (!v) post { if (now != null) turn(if (page == Yr.KP_MAIN) Yr.KP_MORE else Yr.KP_MAIN) }
            }
        init {
            gravity = Gravity.CENTER
            maxLines = 1
            includeFontPadding = false
            setTextColor(Color.WHITE)
            typeface = Typeface.DEFAULT
            val g = (2.5f * d).toInt()
            background = android.graphics.drawable.InsetDrawable(face, g)
            setPadding(g, 0, g, 0)
            color()
        }
        fun look(t: String, on: Boolean, locked: Boolean) {
            text = t
            setTextSize(TypedValue.COMPLEX_UNIT_DIP, if (t.length == 1) 19f else 13f)
            this.on = on
            face.setStroke(if (locked) (2 * d).toInt() else 0, Color.WHITE)      // (stays so)
            color()
        }
        private fun color() = face.setColor(if (on) 0xFF3D6FC4.toInt() else if (down) 0xFF808085.toInt() else ((if (glass) 0xB3 else 0xFF) shl 24) or (if (types) 0x45454A else 0x303034))
        override fun onTouchEvent(e: MotionEvent): Boolean {
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> { down = true; performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP) }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> down = false
            }
            return true
        }
        override fun onInitializeAccessibilityNodeInfo(i: AccessibilityNodeInfo) {
            super.onInitializeAccessibilityNodeInfo(i)
            i.viewIdResourceName = "pad-%02x".format(usage)      // (as the pages' test tags: what is written on it changes)
            i.className = "android.widget.Button"
        }
        override fun onDetachedFromWindow() { super.onDetachedFromWindow(); if (usage != Yr.KP_FLIP) down = false }
    }
}
