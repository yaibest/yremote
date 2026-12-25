// What the pages share: the look, a page's bar, a question, a line in a list.
package best.yai.yremote

import android.os.Build
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

@Composable
fun Look(dark: Boolean = isSystemInDarkTheme(), content: @Composable () -> Unit) {
    val c = LocalContext.current
    MaterialTheme(when {
        Build.VERSION.SDK_INT >= 31 -> if (dark) dynamicDarkColorScheme(c) else dynamicLightColorScheme(c)
        dark -> darkColorScheme(primary = Color(0xFF9DBDF5), background = Color(0xFF121316), surface = Color(0xFF121316))
        else -> lightColorScheme(primary = Color(0xFF2F62B5), background = Color(0xFFFBFBFC), surface = Color(0xFFFBFBFC))
    }, content = content)
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun Page(title: String, back: (() -> Unit)?, actions: @Composable RowScope.() -> Unit = {}, bottom: @Composable () -> Unit = {}, content: @Composable (PaddingValues) -> Unit) {
    Scaffold(topBar = {
        TopAppBar({ Text(title, maxLines = 1, overflow = TextOverflow.Ellipsis) }, navigationIcon = {
            if (back != null) IconButton(back, Modifier.testTag("back")) { Icon(Icons.AutoMirrored.Filled.ArrowBack, w(R.string.back)) }
        }, actions = actions)
    }, bottomBar = bottom, content = content)
}

/** The tags as the tests' ids; each window of its own (a dialog, a sheet) says it again. */
@OptIn(ExperimentalComposeUiApi::class)
fun Modifier.ids() = semantics { testTagsAsResourceId = true }

/** A question, or (no yes) a line to be read. */
@Composable
fun Ask(title: String, text: String? = null, yes: String? = null, no: String? = w(R.string.cancel), leave: () -> Unit, extra: (@Composable () -> Unit)? = null, go: () -> Unit = {}) {
    AlertDialog(leave, modifier = Modifier.ids(), confirmButton = { TextButton({ leave(); go() }, Modifier.testTag("yes")) { Text(yes ?: w(R.string.ok)) } },
        dismissButton = if (yes != null && no != null) ({ TextButton(leave) { Text(no) } }) else null,
        title = { Text(title, style = MaterialTheme.typography.titleMedium) },
        text = if (text != null || extra != null) ({ Column(verticalArrangement = Arrangement.spacedBy(12.dp)) { if (text != null) Text(text); extra?.invoke() } }) else null)
}

/** Nothing to show, and why. */
@Composable
fun Empty(icon: ImageVector, title: String, modifier: Modifier = Modifier, text: String? = null, more: @Composable ColumnScope.() -> Unit = {}) {
    Column(modifier.fillMaxWidth().padding(32.dp), Arrangement.spacedBy(10.dp), Alignment.CenterHorizontally) {
        Icon(icon, null, Modifier.size(44.dp), MaterialTheme.colorScheme.outline)
        Text(title, style = MaterialTheme.typography.titleMedium, textAlign = TextAlign.Center)
        if (text != null) Text(text, Modifier.widthIn(max = 360.dp), MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center)
        more()
    }
}

@Composable
fun Header(text: String) = Text(text, Modifier.padding(start = 16.dp, end = 16.dp, top = 18.dp, bottom = 6.dp), MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.labelLarge)

@Composable
fun Note(text: String, modifier: Modifier = Modifier, bad: Boolean = false) =
    Text(text, modifier.padding(horizontal = 16.dp, vertical = 4.dp), if (bad) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)

@Composable
fun Item(text: String, icon: ImageVector? = null, tag: String = "", enabled: Boolean = true, bad: Boolean = false, on: Boolean = false, tap: () -> Unit) {
    val c = if (!enabled) MaterialTheme.colorScheme.outline else if (bad) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurface
    DropdownMenuItem({ Text(text, color = c, maxLines = 1, overflow = TextOverflow.Ellipsis) }, tap, Modifier.testTag(tag), enabled = enabled,
        leadingIcon = { if (icon != null) Icon(icon, null, tint = if (on) MaterialTheme.colorScheme.primary else c) })
}

@Composable
fun Line(modifier: Modifier = Modifier, content: @Composable RowScope.() -> Unit) =
    Row(modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 6.dp), Arrangement.spacedBy(10.dp), Alignment.CenterVertically, content)
