// The platform and the account (libyremote viewer/book.h, viewer/account.h), what this device keeps, and the licences.
package best.yai.yremote

import android.content.Intent
import android.net.Uri
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/** false: nothing on this device opens it */
fun browse(url: String) = runCatching { app.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }.isSuccess

@Composable
fun SettingsPage(back: () -> Unit) {
    var clearing by remember { mutableStateOf(false) }
    var removing by remember { mutableStateOf(false) }
    val url = book.account.url
    LaunchedEffect(url) { if (url.isNotEmpty()) browse(url) }          // (the browser, once)
    DisposableEffect(Unit) { onDispose { if (book.account.linking) book.linkStop() } }

    Page(w(R.string.settings), back) { pad ->
        Column(Modifier.padding(pad).imePadding().fillMaxSize().verticalScroll(rememberScrollState()).widthIn(max = 640.dp)) {
            PlatformPart { removing = true }
            if (book.platform.id.isNotEmpty()) AccountPart()
            Spacer(Modifier.height(22.dp))
            Bad(w(R.string.clear_local)) { clearing = true }
            Note(w(R.string.clear_local_d))
            Spacer(Modifier.height(14.dp))
            Line { Text(w(R.string.version), Modifier.weight(1f)); Text(BuildConfig.VERSION_NAME, color = MaterialTheme.colorScheme.onSurfaceVariant) }
            TextButton({ router.page = Router.Page.Licenses }, Modifier.padding(horizontal = 4.dp)) { Text(w(R.string.licenses)) }
        }
    }
    if (clearing) Ask(w(R.string.clear_local), w(R.string.clear_local_d), w(R.string.clear), leave = { clearing = false }) { book.clear() }
    if (removing) Ask(w(R.string.platform_remove), w(R.string.platform_remove_d), w(R.string.platform_remove), leave = { removing = false }) { book.removePlatform() }
}

@Composable
private fun Bad(text: String, tap: () -> Unit) =
    TextButton(tap, Modifier.padding(horizontal = 4.dp), colors = ButtonDefaults.textButtonColors(contentColor = MaterialTheme.colorScheme.error)) { Text(text) }

@Composable
private fun PlatformPart(remove: () -> Unit) {
    var address by remember { mutableStateOf("") }
    val p = book.platform
    Header(w(R.string.platform))
    if (p.id.isEmpty() || p.busy) {
        val use = { book.usePlatform(address.trim()) }
        Field(address, w(R.string.platform_address), "platform-address", hint = w(R.string.platform_hint), type = KeyboardType.Uri, action = ImeAction.Go, done = use) { address = it }
        Line {
            Button(use, Modifier.testTag("platform-use"), enabled = address.isNotEmpty() && !p.busy) { Text(w(if (p.busy) R.string.fetching else R.string.platform_use)) }
            if (p.busy) CircularProgressIndicator(Modifier.size(22.dp))
        }
        if (p.why != 0) Note(platformWhy(p), bad = true)
        Note(w(R.string.platform_d))
    } else {
        Line { Text(p.name, Modifier.weight(1f)); Text(p.address, color = MaterialTheme.colorScheme.onSurfaceVariant) }
        Bad(w(R.string.platform_remove), remove)
    }
}

@Composable
private fun AccountPart() {
    var name by remember { mutableStateOf("") }
    var password by remember { mutableStateOf("") }
    val a = book.account
    Header(w(R.string.account))
    when {
        a.number != 0L -> {
            Line(Modifier.testTag("account")) { Text(a.login.ifEmpty { a.number.toString() }) }
            Bad(w(R.string.logout)) { book.logout() }
        }
        a.linking -> {
            Line { CircularProgressIndicator(Modifier.size(22.dp)); Text(if (a.code.isEmpty()) w(R.string.logging_in) else w(R.string.login_link_d, a.code)) }
            Line(content = {
                if (a.url.isNotEmpty()) OutlinedButton({ browse(a.url) }) { Text(w(R.string.login_link_open)) }
                TextButton({ book.linkStop() }) { Text(w(R.string.cancel)) }
            })
        }
        else -> {
            val login = { if (!a.busy && name.isNotEmpty() && password.isNotEmpty()) { book.login(name.trim(), password); password = "" } }
            Line { Button({ book.link() }, Modifier.testTag("login-link"), enabled = !a.busy) { Text(w(R.string.login_link)) } }
            Field(name, w(R.string.login_name), "login-name", type = KeyboardType.Email) { name = it }
            Field(password, w(R.string.login_password), "login-password", secret = true, action = ImeAction.Go, done = login) { password = it }
            Line(Modifier, { OutlinedButton(login, Modifier.testTag("login"), enabled = !a.busy && name.isNotEmpty() && password.isNotEmpty()) { Text(w(if (a.busy) R.string.logging_in else R.string.login)) } })
            if (a.why != 0) Note(a.text.ifEmpty { w(R.string.login_failed) }, bad = true)
        }
    }
    if (a.number == 0L) Note(w(R.string.account_d))
}

@Composable
fun LicensesPage(back: () -> Unit) {
    val lines by produceState(emptyList<String>()) { value = withContext(Dispatchers.IO) { app.assets.open("THIRD-PARTY-LICENSES.txt").bufferedReader().readLines() } }
    Page(w(R.string.licenses), back) { pad ->
        LazyColumn(Modifier.padding(pad).padding(horizontal = 12.dp).navigationBarsPadding(), verticalArrangement = Arrangement.Top) {
            items(lines) { Text(it, fontFamily = FontFamily.Monospace, fontSize = 10.sp, lineHeight = 13.sp) }
        }
    }
}
