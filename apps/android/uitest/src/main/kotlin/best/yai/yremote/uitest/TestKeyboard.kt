// An input method without keys: the test says what it writes, a letter at a time or composed as one for Chinese does.
package best.yai.yremote.uitest

import android.graphics.Color
import android.inputmethodservice.InputMethodService
import android.view.View

class TestKeyboard : InputMethodService() {
    override fun onCreate() { super.onCreate(); now = this }
    override fun onDestroy() { now = null; super.onDestroy() }
    override fun onEvaluateFullscreenMode() = false
    /** (as high as it says: the system's own room for it is as high as the screen) */
    override fun onCreateInputView() = object : View(this) {
        override fun onMeasure(w: Int, h: Int) = setMeasuredDimension(MeasureSpec.getSize(w), (220 * resources.displayMetrics.density).toInt())
    }.apply { setBackgroundColor(Color.DKGRAY) }
    companion object {
        @Volatile var now: TestKeyboard? = null; private set
        const val ID = "best.yai.yremote.uitest/.TestKeyboard"
    }
}
