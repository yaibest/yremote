// One computer's page: everything that can be done with it, in sight.
package best.yai.yremote

import android.text.format.DateUtils
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material.icons.outlined.Terminal
import androidx.compose.material.icons.outlined.Visibility
import androidx.compose.material3.Button
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.shape.RoundedCornerShape
import best.yai.yremote.engine.Yr

@Composable
fun ComputerPage(c: Computer, back: (() -> Unit)?, rename: (Computer) -> Unit) = Page(c.name, back) { pad ->
    Column(Modifier.padding(pad).fillMaxSize().verticalScroll(rememberScrollState()), horizontalAlignment = Alignment.CenterHorizontally) {
        Column(Modifier.widthIn(max = 480.dp).fillMaxWidth().padding(horizontal = 16.dp, vertical = 12.dp), Arrangement.spacedBy(8.dp), Alignment.CenterHorizontally) {
            Icon(c.icon, null, Modifier.size(72.dp), if (c.online == BookEngine.ON_NO) MaterialTheme.colorScheme.outline else MaterialTheme.colorScheme.primary)
            Text(c.name, style = MaterialTheme.typography.titleLarge, textAlign = TextAlign.Center)
            if (c.online != 0) Online(c)
            Button({ router.open(c) }, Modifier.padding(top = 8.dp).fillMaxWidth().testTag("enter"), contentPadding = PaddingValues(14.dp)) { Text(w(R.string.enter), style = MaterialTheme.typography.titleMedium) }
            Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Way(R.string.look_only, Icons.Outlined.Visibility, Modifier.weight(1f)) { router.open(c, look = true) }
                Way(R.string.open_files, Icons.Outlined.Folder, Modifier.weight(1f)) { router.open(c, Tool.FILES) }
                Way(R.string.open_term, Icons.Outlined.Terminal, Modifier.weight(1f)) { router.open(c, Tool.TERMINAL) }
            }
        }
        Column(Modifier.widthIn(max = 640.dp).padding(vertical = 8.dp)) {
            Fact(w(if (c.number) R.string.number else R.string.address), if (c.number) numberText(c.target.toLong()) else c.target)
            when (c.os) { Yr.OS_MAC -> "macOS"; Yr.OS_WINDOWS -> "Windows"; Yr.OS_LINUX -> "Linux"; else -> null }?.let { Fact(w(R.string.system), it) }
            if (c.last > 0) Fact(w(R.string.last), DateUtils.formatDateTime(app, c.last * 1000, DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_SHOW_TIME or DateUtils.FORMAT_ABBREV_MONTH))
            HorizontalDivider(Modifier.padding(16.dp, 8.dp))
            Keep(c, { rename(c) }) { text, icon, bad, tap ->
                val color = if (bad) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurface
                Line(Modifier.clickable(onClick = tap)) {
                    Icon(icon, null, Modifier.padding(end = 8.dp), color)
                    Text(w(text), Modifier.padding(vertical = 10.dp), color, style = MaterialTheme.typography.bodyLarge)
                }
            }
        }
    }
}

@Composable
private fun Way(text: Int, icon: ImageVector, modifier: Modifier, tap: () -> Unit) = FilledTonalButton(tap, modifier, shape = RoundedCornerShape(16.dp), contentPadding = PaddingValues(6.dp, 12.dp)) {
    Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Icon(icon, null)
        Text(w(text), maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.labelMedium)
    }
}

@Composable
private fun Fact(name: String, value: String) = Line {
    Text(name, Modifier.weight(1f).padding(vertical = 6.dp), MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
    Text(value, style = MaterialTheme.typography.bodyMedium)
}
