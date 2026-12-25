// The other computer's pointer, drawn here (no delay): its kind as the host says (YR_CK_*), the tip at the view's middle.
package best.yai.yremote.screen

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.view.View

internal class Pointer(context: Context) : View(context) {
    private val d = resources.displayMetrics.density
    private var kind = 0
    private val shape = Path()
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { setShadowLayer(1.5f * d, 0f, d, 0x59000000) }
    private val rim = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeWidth = d; strokeJoin = Paint.Join.ROUND; color = Color.BLACK }
    val middle = 20 * d

    init { show(1) }

    fun show(k: Int) {
        if (k == kind) return
        kind = k
        shape.reset()
        fun line(vararg p: Float) {
            shape.moveTo(p[0], p[1])
            for (i in 2 until p.size step 2) shape.lineTo(p[i], p[i + 1])
            shape.close()
        }
        val side = floatArrayOf(-10f, 0f, -5f, -5f, -5f, -1.5f, 5f, -1.5f, 5f, -5f, 10f, 0f, 5f, 5f, 5f, 1.5f, -5f, 1.5f, -5f, 5f)
        when (k) {
            3 -> line(-3.5f, -9f, 3.5f, -9f, 3.5f, -7f, 1f, -7f, 1f, 7f, 3.5f, 7f, 3.5f, 9f, -3.5f, 9f, -3.5f, 7f, -1f, 7f, -1f, -7f, -3.5f, -7f)   // text: an I
            4, 5, 6 -> {     // to a side, up and down, every way
                if (k != 5) line(*side)
                if (k != 4) line(*FloatArray(side.size) { side[it xor 1] })
            }
            7 -> { shape.addCircle(0f, 0f, 8f, Path.Direction.CW); shape.addRect(-5f, -1.5f, 5f, 1.5f, Path.Direction.CW) }     // not allowed
            else -> line(0f, 0f, 0f, 16.5f, 3.8f, 13f, 6.3f, 18.8f, 8.9f, 17.7f, 6.4f, 12f, 11.7f, 12f)     // the arrow (and the hand: a filled one)
        }
        shape.transform(android.graphics.Matrix().apply { setScale(d, d) })
        fill.color = if (k == 2) 0xFFFFCC00.toInt() else Color.WHITE
        invalidate()
    }

    override fun onDraw(c: Canvas) {
        c.translate(middle, middle)
        c.drawPath(shape, fill)
        c.drawPath(shape, rim)
    }
}
