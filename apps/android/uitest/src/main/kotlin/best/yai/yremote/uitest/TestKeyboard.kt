// An input method without keys: the test says what it writes, a letter at a time or composed as one for Chinese does.
package best.yai.yremote.uitest

import android.graphics.Color
import android.inputmethodservice.InputMethodService
import android.view.View
import android.view.ViewGroup

class TestKeyboard : InputMethodService() {
    override fun onCreate() { super.onCreate(); now = this }
    override fun onDestroy() { now = null; super.onDestroy() }
    override fun onEvaluateFullscreenMode() = false
    override fun onCreateInputView() = View(this).apply {
        setBackgroundColor(Color.DKGRAY)
        layoutParams = ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, (220 * resources.displayMetrics.density).toInt())
        minimumHeight = (220 * resources.displayMetrics.density).toInt()
    }
    companion object {
        @Volatile var now: TestKeyboard? = null; private set
        const val ID = "best.yai.yremote.uitest/.TestKeyboard"
    }
}
