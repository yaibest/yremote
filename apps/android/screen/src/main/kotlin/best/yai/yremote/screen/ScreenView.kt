// The screen: the picture, the pointer over it, the fingers and the keys. No rule here: the fingers go to the engine, which
// says where the picture and the pointer are (libyremote viewer/touch.h).
package best.yai.yremote.screen

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.graphics.Rect
import android.graphics.drawable.GradientDrawable
import android.os.Build
import android.text.InputType
import android.view.Choreographer
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.KeyCharacterMap
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import android.widget.FrameLayout
import android.widget.TextView
import best.yai.yremote.engine.Engine
import best.yai.yremote.engine.Yr

@SuppressLint("ViewConstructor")
class ScreenView(context: Context, private val session: RemoteSession) : FrameLayout(context), SurfaceHolder.Callback, Choreographer.FrameCallback {
    private val density = resources.displayMetrics.density
    private val painter = Engine.painterNew()
    private val surface = SurfaceView(context)
    private val pointer = Pointer(context)
    private val composing = TextView(context)
    private val input = context.getSystemService(InputMethodManager::class.java)
    private val at = FloatArray(7)
    private val ids = IntArray(16)
    private val xy = FloatArray(32)
    private var running = false
    private var idle = 0
    private var cover = 0f
    private var keyboard = false

    init {
        setBackgroundColor(Color.BLACK)
        isFocusable = true
        isFocusableInTouchMode = true
        defaultFocusHighlightEnabled = false
        addView(surface, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        val side = (40 * density).toInt()
        addView(pointer, LayoutParams(side, side))
        composing.setTextColor(Color.WHITE)
        composing.textSize = 20f
        composing.setPadding((8 * density).toInt(), (4 * density).toInt(), (8 * density).toInt(), (4 * density).toInt())
        composing.background = GradientDrawable().apply { setColor(0xE6303236.toInt()); cornerRadius = 6 * density }
        composing.visibility = GONE
        addView(composing, LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT, Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL))
        surface.holder.addCallback(this)
        session.painter = painter
        session.onNews = { draw(); wake() }
        session.onSign = { performHapticFeedback(HapticFeedbackConstants.LONG_PRESS) }
        requestFocus()                 // (a real keyboard's keys)
    }

    fun end() {
        Choreographer.getInstance().removeFrameCallback(this)
        running = true                 // (none begins again)
        session.onNews = null
        session.onSign = null
        session.painter = 0
        Engine.painterFree(painter)
    }

    /** Compose's news: the keyboard wanted or not, and what lies over the picture at the bottom (dp). */
    fun follow(keys: Boolean, over: Float) {
        if (cover != over) { cover = over; area() }
        if (keyboard == keys) return
        keyboard = keys
        if (keys) { requestFocus(); post { ime() } } else { hide(); input.hideSoftInputFromWindow(windowToken, 0) }
    }
    private fun ime() { if (keyboard && hasWindowFocus()) { requestFocus(); input.showSoftInput(this, 0) } }
    override fun onWindowFocusChanged(has: Boolean) {
        super.onWindowFocusChanged(has)
        if (has) post { ime() }        // (asked for from a menu: a window of its own, in front until now)
    }

    // MARK: drawing

    override fun surfaceCreated(h: SurfaceHolder) {
        if (Build.VERSION.SDK_INT >= 30) {     // (a screen of 120 Hz goes at 60 for one that does not say)
            val most = display?.supportedModes?.maxOfOrNull { it.refreshRate } ?: 0f
            if (most > 0) quietly { h.surface.setFrameRate(most, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT) }
        }
        Engine.painterSurface(painter, h.surface)
    }
    override fun surfaceChanged(h: SurfaceHolder, format: Int, w: Int, ht: Int) { Engine.painterSurface(painter, h.surface); draw() }
    override fun surfaceDestroyed(h: SurfaceHolder) = Engine.painterSurface(painter, null)

    override fun onSizeChanged(w: Int, h: Int, ow: Int, oh: Int) {
        super.onSizeChanged(w, h, ow, oh)
        if (Build.VERSION.SDK_INT >= 29) systemGestureExclusionRects = listOf(Rect(0, 0, w, h))
        area()
    }
    private fun area() {
        if (session.h == 0L || width == 0) return
        Engine.area(session.h, width / density, height / density, density, cover)
        draw()
        wake()
    }

    private fun draw() {
        if (session.h == 0L) return
        val size = Engine.show(session.h, painter, density, at)
        if (size != 0) session.pictureSize(size)
        pointer.visibility = if (session.seen && session.canControl) VISIBLE else GONE
        pointer.show(session.cursor)
        pointer.translationX = at[4] * density - pointer.middle
        pointer.translationY = at[5] * density - pointer.middle
    }

    private fun wake() {
        idle = 0
        if (!running) { running = true; Choreographer.getInstance().postFrameCallback(this) }
    }
    override fun doFrame(ns: Long) {
        running = false
        if (session.h == 0L) return
        if (Engine.tick(session.h, ns / 1e9)) { draw(); idle = 0 } else idle++
        if (idle <= 30) { running = true; Choreographer.getInstance().postFrameCallback(this) }   // (nothing for half a second: no frame until something happens)
    }

    // MARK: fingers

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (session.h == 0L) return false
        val what = when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> { requestUnbufferedDispatch(e); Yr.TP_DOWN }     // (each move as it comes, not once a frame)
            MotionEvent.ACTION_POINTER_DOWN -> Yr.TP_DOWN
            MotionEvent.ACTION_MOVE -> Yr.TP_MOVE
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> Yr.TP_UP
            MotionEvent.ACTION_CANCEL -> Yr.TP_CANCEL
            else -> return true
        }
        var n = 0
        fun add(i: Int) {
            ids[n] = e.getPointerId(i) + 1
            xy[2 * n] = e.getX(i) / density
            xy[2 * n + 1] = e.getY(i) / density
            n++
        }
        if (what == Yr.TP_DOWN || what == Yr.TP_UP) add(e.actionIndex) else for (i in 0 until minOf(e.pointerCount, ids.size)) add(i)
        Engine.fingers(session.h, what, ids, xy, n, e.eventTime / 1000.0)
        draw()
        wake()
        return true
    }

    // MARK: keys

    override fun onKeyDown(code: Int, e: KeyEvent) = key(e, true) || super.onKeyDown(code, e)
    override fun onKeyUp(code: Int, e: KeyEvent) = key(e, false) || super.onKeyUp(code, e)

    private fun key(e: KeyEvent, down: Boolean): Boolean {
        val soft = e.deviceId == KeyCharacterMap.VIRTUAL_KEYBOARD || e.flags and KeyEvent.FLAG_SOFT_KEYBOARD != 0
        val usage = HardKeys.usage(e.keyCode)
        if (soft) {      // an input method's: what it means, not where it lies on a keyboard
            val c = e.unicodeChar
            if (c >= 0x20 && !e.isCtrlPressed && !e.isAltPressed) { if (down) session.text(String(Character.toChars(c))); return true }
            if (usage == 0) return false
            if (down && usage < 0xe0) session.tapKey(usage)
            return true
        }
        if (usage == 0) return false
        if (e.repeatCount == 0) session.key(usage, down)
        return true
    }

    override fun onCheckIsTextEditor() = keyboard
    override fun onCreateInputConnection(o: EditorInfo): InputConnection? {
        if (!keyboard) return null
        o.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
        o.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN or EditorInfo.IME_ACTION_NONE
        o.initialSelStart = 0
        o.initialSelEnd = 0
        return Typing()
    }

    /** An empty line: what the input method finishes goes to the other computer and the line is empty again; what it is
     *  still making is shown over the picture. */
    private inner class Typing : BaseInputConnection(this@ScreenView, true) {
        private fun done(s: String) {
            editable?.clear()
            hide()
            if (s.isNotEmpty()) session.text(s)
            input.updateSelection(this@ScreenView, 0, 0, -1, -1)
        }
        override fun commitText(t: CharSequence?, pos: Int): Boolean { done(t?.toString() ?: ""); return true }
        override fun setComposingText(t: CharSequence?, pos: Int): Boolean {
            val ok = super.setComposingText(t, pos)
            if (t.isNullOrEmpty()) hide() else { composing.text = t; composing.translationY = -(cover + 8) * density; composing.visibility = VISIBLE }
            return ok
        }
        override fun finishComposingText(): Boolean {
            val s = editable?.toString() ?: ""
            super.finishComposingText()
            if (s.isNotEmpty()) done(s)
            return true
        }
        override fun deleteSurroundingText(before: Int, after: Int): Boolean {
            if (!editable.isNullOrEmpty()) return super.deleteSurroundingText(before, after)
            repeat(minOf(before, 64)) { session.tapKey(0x2a) }
            repeat(minOf(after, 64)) { session.tapKey(0x4c) }
            return true
        }
        override fun performEditorAction(a: Int): Boolean { session.tapKey(0x28); return true }
    }
    private fun hide() { composing.visibility = GONE }
}
