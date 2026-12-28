// The screen: the picture, the pointer over it, the fingers, a mouse and the keyboards. No rule here: what they do goes to
// the engine, which says where the picture and the pointer are (libyremote viewer/touch.h).
package best.yai.yremote.screen

import android.annotation.SuppressLint
import android.content.Context
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.Rect
import android.graphics.drawable.GradientDrawable
import android.os.Build
import android.text.InputType
import android.view.Choreographer
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.InputDevice
import android.view.KeyCharacterMap
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.PointerIcon
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.VelocityTracker
import android.view.View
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
    private var front = false
    private var fill = false
    private var split = false
    private var types = false          // a real keyboard's letters go through this device's input method
    private var low = 0f               // the lower part something else is drawn over (dp)
    private val glass = Glass(context)
    private val mouseKeys = MouseKeysView(context, session)
    private val keypad = KeypadView(context, session)
    private var held = 0               // the mouse's buttons (MotionEvent.BUTTON_*)
    private var over = false           // it is over this view, nothing between
    private var edge = Rect()
    private var pad: VelocityTracker? = null      // two fingers on a trackpad
    private var padX = 0f
    private var padY = 0f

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
        addView(glass, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        mouseKeys.visibility = GONE
        addView(mouseKeys)
        keypad.visibility = GONE
        addView(keypad)
        surface.holder.addCallback(this)
        session.painter = painter
        session.onNews = { draw(); wake() }
        session.onSign = { performHapticFeedback(HapticFeedbackConstants.LONG_PRESS) }
    }

    fun end() {
        Choreographer.getInstance().removeFrameCallback(this)
        running = true                 // (none begins again)
        session.onNews = null
        session.onSign = null
        session.painter = 0
        Engine.painterFree(painter)
    }

    /** Compose's news: the keyboard wanted or not, what lies over the picture at the bottom (dp; low: without the keyboard),
     *  the picture as high as what is left, whether a real keyboard's keys are this view's. */
    fun follow(keys: Boolean, over: Float, low: Float, fill: Boolean, split: Boolean, front: Boolean) {
        if (this.split != split && session.h != 0L) { this.split = split; Engine.split(session.h, split) }
        if (this.fill != fill && session.h != 0L) { this.fill = fill; Engine.fill(session.h, fill) }
        if (cover != over || this.low != low) { cover = over; this.low = low; edges(); area() }
        if (front && (!this.front || !hasFocus())) requestFocus()      // (again when another page was in front)
        if (front && !this.front && !keys) input.hideSoftInputFromWindow(windowToken, 0)      // (that page's: a terminal's)
        this.front = front
        if (keyboard != keys) {
            keyboard = keys
            // (it had the focus before, and none to type into then: said again, or the input method writes to nothing of ours)
            if (keys) { requestFocus(); input.restartInput(this); post { ime() } } else { hide(); input.hideSoftInputFromWindow(windowToken, 0) }
        }
        typing()
    }
    fun keys(k: MouseKeys?) = mouseKeys.at(k)
    /** The drawn keyboard; wide: the room it has across (dp). */
    fun pad(b: BoardAt?, wide: Float) { keypad.at(b, wide); keypad.looks(session.mods, session.locked, session.os) }

    private fun typing() {
        val real = resources.configuration.keyboard == Configuration.KEYBOARD_QWERTY
        val on = session.typing && real && session.acts && front
        if (on == types) return
        types = on
        session.types(on)
        hide()
        input.restartInput(this)
    }
    override fun onConfigurationChanged(c: Configuration) { super.onConfigurationChanged(c); typing() }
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
        edges()
        area()
    }
    /** The system's swipe from a side (back) would take a finger's way: not on the pad, or where there is none, not at all.
     *  (It lets us have 200 dp of a side.) */
    private fun edges() {
        if (Build.VERSION.SDK_INT < 29) return
        val r = if (low == 0f) Rect(0, 0, width, height) else if (fill) Rect(0, (height - low * density).toInt(), width, height)
            else Rect(0, (at[1] * density).toInt(), width, ((at[1] + at[3]) * density).toInt())
        if (r != edge) { edge = r; systemGestureExclusionRects = listOf(r) }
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
        session.zoomedTo(at[6])
        if (low > 0 && !fill) edges()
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

    /** What takes the fingers: a view beside the mouse's buttons, so that the system gives each its own finger. */
    @SuppressLint("ClickableViewAccessibility")
    private inner class Glass(c: Context) : View(c) {
        override fun onTouchEvent(e: MotionEvent) = if (mouse(e)) press(e) else fingers(e)
        override fun onHoverEvent(e: MotionEvent) = mouse(e) && hover(e)
        override fun onGenericMotionEvent(e: MotionEvent) = if (mouse(e)) press(e) else super.onGenericMotionEvent(e)
        /** The computer's own pointer is where the mouse is: over the picture the phone's is not shown. */
        override fun onResolvePointerIcon(e: MotionEvent, i: Int): PointerIcon? {
            val x = e.x / density
            val y = e.y / density
            val on = over && pointer.visibility == VISIBLE && x >= at[0] && x < at[0] + at[2] && y >= at[1] && y < minOf(at[1] + at[3], height / density - cover)
            return if (on) PointerIcon.getSystemIcon(context, PointerIcon.TYPE_NULL) else super.onResolvePointerIcon(e, i)
        }
    }

    private fun fingers(e: MotionEvent): Boolean {
        if (session.h == 0L) return false
        val what = when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> { glass.requestUnbufferedDispatch(e); Yr.TP_DOWN }     // (each move as it comes, not once a frame)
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

    // MARK: a mouse, a trackpad

    private fun mouse(e: MotionEvent) = e.isFromSource(InputDevice.SOURCE_MOUSE) && e.getToolType(0) != MotionEvent.TOOL_TYPE_STYLUS

    private fun hover(e: MotionEvent): Boolean {
        if (session.h == 0L) return false
        over = e.actionMasked != MotionEvent.ACTION_HOVER_EXIT
        if (!over) Engine.mouseGone(session.h) else Engine.mouse(session.h, e.x / density, e.y / density)
        draw()
        wake()
        return true
    }

    private fun press(e: MotionEvent): Boolean {
        if (session.h == 0L) return false
        val what = e.actionMasked
        if (what == MotionEvent.ACTION_SCROLL) {     // (a wheel: + away from the person, + to the right)
            Engine.wheel(session.h, -e.getAxisValue(MotionEvent.AXIS_HSCROLL), e.getAxisValue(MotionEvent.AXIS_VSCROLL), true)
            wake()
            return true
        }
        if (Build.VERSION.SDK_INT >= 34 && gesture(e)) return true
        val end = what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_CANCEL
        val x = e.x / density
        val y = e.y / density
        this.over = true
        if (what == MotionEvent.ACTION_DOWN) glass.requestUnbufferedDispatch(e)
        Engine.mouse(session.h, x, y)
        // (one that says no button when it is pressed: the first)
        val now = if (end) 0 else if (e.buttonState == 0 && (what == MotionEvent.ACTION_DOWN || what == MotionEvent.ACTION_MOVE)) MotionEvent.BUTTON_PRIMARY else e.buttonState
        for ((m, b) in buttons) if (now and m != held and m) Engine.mouseButton(session.h, b, now and m != 0, x, y)
        held = now
        draw()
        wake()
        return true
    }

    /** What a trackpad's two fingers do, which the system gives as a finger that moves, or two that part. */
    @androidx.annotation.RequiresApi(34)
    private fun gesture(e: MotionEvent): Boolean {
        val over = e.actionMasked == MotionEvent.ACTION_UP || e.actionMasked == MotionEvent.ACTION_CANCEL
        if (e.classification == MotionEvent.CLASSIFICATION_PINCH) {
            var f = e.getAxisValue(MotionEvent.AXIS_GESTURE_PINCH_SCALE_FACTOR)
            for (i in 0 until e.historySize) f *= e.getHistoricalAxisValue(MotionEvent.AXIS_GESTURE_PINCH_SCALE_FACTOR, i)
            if (e.actionMasked == MotionEvent.ACTION_MOVE && f > 0) Engine.pinch(session.h, f, (e.x + e.getX(e.pointerCount - 1)) / 2 / density, (e.y + e.getY(e.pointerCount - 1)) / 2 / density)
            draw()
            wake()
            return true
        }
        if (e.classification != MotionEvent.CLASSIFICATION_TWO_FINGER_SWIPE && pad == null) return false
        if (e.actionMasked == MotionEvent.ACTION_DOWN) { pad?.recycle(); pad = VelocityTracker.obtain(); padX = e.x; padY = e.y }
        val v = pad ?: return true
        v.addMovement(e)
        val dx = e.x - padX
        val dy = e.y - padY
        padX = e.x
        padY = e.y
        if (dx != 0f || dy != 0f) Engine.wheel(session.h, dx / density, dy / density, false)
        if (over) {
            v.computeCurrentVelocity(1000)
            if (e.actionMasked == MotionEvent.ACTION_UP) Engine.wheelRun(session.h, v.xVelocity / density, v.yVelocity / density, e.eventTime / 1000.0)
            v.recycle()
            pad = null
        }
        wake()
        return true
    }

    // MARK: keys

    /** A real keyboard's keys come here before an input method sees them: only what the engine leaves to it goes on. */
    override fun onKeyPreIme(code: Int, e: KeyEvent): Boolean {
        val usage = HardKeys.usage(e.keyCode)
        if (soft(e) || usage == 0) return super.onKeyPreIme(code, e)
        // (one held is sent again by the engine; the system's own repeats only for what is the input method's)
        if (e.repeatCount == 0) taken[usage] = session.key(usage, e.action == KeyEvent.ACTION_DOWN, composing.visibility == VISIBLE)
        return taken[usage]
    }
    private val taken = BooleanArray(256)
    private fun soft(e: KeyEvent) = e.deviceId == KeyCharacterMap.VIRTUAL_KEYBOARD || e.flags and KeyEvent.FLAG_SOFT_KEYBOARD != 0

    override fun onKeyDown(code: Int, e: KeyEvent) = key(e, true) || super.onKeyDown(code, e)
    override fun onKeyUp(code: Int, e: KeyEvent) = key(e, false) || super.onKeyUp(code, e)

    private fun key(e: KeyEvent, down: Boolean): Boolean {
        val usage = HardKeys.usage(e.keyCode)
        if (soft(e)) {      // an input method's: what it means, not where it lies on a keyboard
            val c = e.unicodeChar
            if (c >= 0x20 && !e.isCtrlPressed && !e.isAltPressed) { if (down) session.text(String(Character.toChars(c))); return true }
            if (usage == 0) return false
            if (down && usage < 0xe0) session.tapKey(usage)
            return true
        }
        if (usage == 0) return false     // (else the input method was to have it and did not take it: the letter it is)
        val c = e.unicodeChar
        if (down && c >= 0x20) session.text(String(Character.toChars(c)))
        return true
    }

    override fun onCheckIsTextEditor() = keyboard || types
    override fun onCreateInputConnection(o: EditorInfo): InputConnection? {
        if (!keyboard && !types) return null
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

    private companion object {
        val buttons = listOf(MotionEvent.BUTTON_PRIMARY to Yr.BTN_LEFT, MotionEvent.BUTTON_SECONDARY to Yr.BTN_RIGHT, MotionEvent.BUTTON_TERTIARY to Yr.BTN_MIDDLE,
            MotionEvent.BUTTON_BACK to Yr.BTN_BACK, MotionEvent.BUTTON_FORWARD to Yr.BTN_FORWARD)
    }
}
