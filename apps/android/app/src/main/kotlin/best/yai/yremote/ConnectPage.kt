// A computer reached for the first time: its number and the temporary code, or its address and direct key.
package best.yai.yremote

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Checkbox
import androidx.compose.material3.LocalTextStyle
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.unit.dp

/** A line to type in; secret: unseen, and no input method learns it. */
@Composable
fun Field(value: String, label: String, tag: String, modifier: Modifier = Modifier, hint: String? = null, secret: Boolean = false, mono: Boolean = false, type: KeyboardType = KeyboardType.Ascii,
          bad: Boolean = false, action: ImeAction = ImeAction.Next, done: (() -> Unit)? = null, set: (String) -> Unit) =
    OutlinedTextField(value, set, modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp).testTag(tag), label = { Text(label) }, placeholder = hint?.let { { Text(it) } },
        singleLine = true, isError = bad, textStyle = if (mono) LocalTextStyle.current.copy(fontFamily = FontFamily.Monospace) else LocalTextStyle.current,
        visualTransformation = if (secret) PasswordVisualTransformation() else VisualTransformation.None,
        keyboardOptions = KeyboardOptions(autoCorrectEnabled = false, keyboardType = if (secret) KeyboardType.Password else type, imeAction = action),
        keyboardActions = if (done != null) KeyboardActions { done() } else KeyboardActions.Default)

@Composable
fun Check(text: String, on: Boolean, modifier: Modifier = Modifier, set: (Boolean) -> Unit) =
    Line(modifier.toggleable(on, onValueChange = set)) { Checkbox(on, null); Text(text) }

@Composable
fun ConnectPage(p: Router.Page.New, back: () -> Unit) {
    var target by remember { mutableStateOf(p.target) }
    var secret by remember { mutableStateOf("") }
    var password by remember { mutableStateOf("") }
    var remember by remember { mutableStateOf(false) }
    var bad by remember { mutableStateOf(false) }
    val first = remember { FocusRequester() }
    val second = remember { FocusRequester() }
    val checked = remember(target) { Book.target(target) }
    val number = checked?.second ?: target.all { it.isDigit() || it == ' ' }
    val paired = checked?.let { book.computer(it.first) }?.paired ?: false
    LaunchedEffect(Unit) { (if (target.isEmpty()) first else second).requestFocus() }

    fun go() {
        if (checked == null) { bad = true; first.requestFocus(); return }
        val t = checked.first
        if (number && book.platform.id.isEmpty()) { router.page = Router.Page.Settings; return }
        // (a code is read out in groups)
        val s = if (number) secret.filter { !it.isWhitespace() } else secret.trim()
        if (s.isEmpty() && if (number) !paired else book.secrets.get(Secrets.Kind.KEY, t).isEmpty()) { second.requestFocus(); return }
        router.go(Connection(t, book.computer(t)?.name ?: if (number) numberText(t.toLong()) else t, s, password, remember && !number, remember && password.isNotEmpty(), p.tool, p.look))
    }
    Page(w(R.string.new_connection), back, { TextButton({ go() }, Modifier.testTag("connect"), enabled = target.isNotEmpty()) { Text(w(R.string.connect)) } }) { pad ->
        Column(Modifier.padding(pad).imePadding().fillMaxSize().verticalScroll(rememberScrollState()).widthIn(max = 640.dp)) {
            Field(target, w(R.string.target), "target", Modifier.focusRequester(first), w(R.string.target_hint), bad = bad) { target = it; bad = false }
            if (bad) Note(w(R.string.target_bad), bad = true)
            Field(secret, w(if (number) R.string.code else R.string.key), "secret", Modifier.focusRequester(second), secret = !number, mono = number) { secret = it }
            Note(w(if (!number) R.string.key_note else if (paired) R.string.code_saved else R.string.code_note))
            Field(password, w(R.string.password), "password", secret = true, action = ImeAction.Go, done = { go() }) { password = it }
            Note(w(R.string.password_note))
            if (!number || password.isNotEmpty()) Check(w(R.string.remember), remember) { remember = it }
            if (number && book.platform.id.isEmpty()) TextButton({ router.page = Router.Page.Settings }, Modifier.padding(horizontal = 8.dp)) { Text(w(R.string.platform_need)) }
        }
    }
}
