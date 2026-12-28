// The lower half of a phone held upright: the drawn pad and the mouse's buttons. The pad is only a picture of one: the
// fingers on it are the screen's under it (ScreenView), so that one may begin on the pad and end above it.
package best.yai.yremote.screen

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import best.yai.yremote.engine.Yr
import androidx.compose.ui.graphics.Color as C

/** hints: lines in the pad's middle, none once they are known. */
@Composable
fun TouchPad(hints: List<String>, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(16.dp)
    Column(modifier.background(C(0xFF1E2023), shape).border(1.dp, C(0xFF33363B), shape).padding(16.dp), Arrangement.spacedBy(6.dp, Alignment.CenterVertically), Alignment.CenterHorizontally) {
        for (h in hints) BasicText(h, style = TextStyle(C(0xFF8A8F98), 13.sp, textAlign = TextAlign.Center))
    }
}

/** The left, the middle and the right button, where they lie on the screen (dp; bottom: from its lower edge). */
data class MouseKeys(val names: List<String>, val left: Float, val bottom: Float, val width: Float, val height: Float = 50f)

/** They are views in the screen's: held with one thumb while another finger moves the pointer, each finger is given to its
 *  own view. (Compose hands both to whichever has one.) */
@SuppressLint("ViewConstructor")
internal class MouseKeysView(context: Context, private val session: RemoteSession) : LinearLayout(context) {
    private val d = resources.displayMetrics.density
    private var now: MouseKeys? = null

    fun at(k: MouseKeys?) {
        if (k == now) return
        if (k?.names != now?.names) {
            removeAllViews()
            for ((i, b) in listOf(Yr.BTN_LEFT, Yr.BTN_MIDDLE, Yr.BTN_RIGHT).withIndex())
                k?.names?.getOrNull(i)?.let { addView(Key(it, b), LayoutParams(0, LayoutParams.MATCH_PARENT, if (i == 1) 0.6f else 1f).apply { if (i > 0) leftMargin = (8 * d).toInt() }) }
        }
        now = k
        visibility = if (k == null) GONE else VISIBLE
        if (k != null) layoutParams = FrameLayout.LayoutParams((k.width * d).toInt(), (k.height * d).toInt(), Gravity.BOTTOM or Gravity.LEFT).apply { leftMargin = (k.left * d).toInt(); bottomMargin = (k.bottom * d).toInt() }
    }

    private inner class Key(name: String, private val button: Int) : TextView(context) {
        private val back = GradientDrawable().apply { cornerRadius = 12 * d; setColor(UP) }
        private var down = false
            set(v) {
                if (field == v) return
                field = v
                session.button(button, v)
                back.setColor(if (v) DOWN else UP)
            }
        init {
            text = name
            contentDescription = name
            gravity = Gravity.CENTER
            textSize = 13f
            maxLines = 1
            setTextColor(Color.argb(200, 255, 255, 255))
            background = back
        }
        @SuppressLint("ClickableViewAccessibility")
        override fun onTouchEvent(e: MotionEvent): Boolean {
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> { down = true; performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY) }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> down = false
            }
            return true
        }
        override fun onDetachedFromWindow() { super.onDetachedFromWindow(); down = false }     // (nothing stays held)
    }
    private companion object { const val UP = 0xEB383B40.toInt(); const val DOWN = 0xFF3D6FC4.toInt() }
}
