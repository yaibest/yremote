// Which page is in front, and the questions over it.
package best.yai.yremote

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.key
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LifecycleEventEffect

@Composable
fun Root() = Look {
    LifecycleEventEffect(Lifecycle.Event.ON_START) { book.refresh() }
    LaunchedEffect(Unit) {
        val t = auto.target
        if (t != null && !auto.used) { auto.used = true; router.go(Connection(t, t, auto.key, auto.password, sound = false)) }
    }
    val list = rememberLazyListState()
    Surface(Modifier.fillMaxSize().ids(), color = MaterialTheme.colorScheme.background) {
        val c = router.connection
        val p = router.page
        when {
            c != null -> key(c) { RemotePage(c) }
            p != null -> {
                val back = { router.page = if (p == Router.Page.Licenses) Router.Page.Settings else null }
                BackHandler(onBack = back)
                when (p) {
                    is Router.Page.New -> key(p) { ConnectPage(p, back) }
                    Router.Page.Scan -> ScanPage(back)
                    Router.Page.Settings -> SettingsPage(back)
                    Router.Page.Licenses -> LicensesPage(back)
                }
            }
            else -> HomePage(list)
        }
        if (router.waiting != null) Box(Modifier.fillMaxSize(), Alignment.Center) {
            Surface(shape = MaterialTheme.shapes.large, tonalElevation = 6.dp, shadowElevation = 6.dp) {
                Row(Modifier.padding(20.dp), Arrangement.spacedBy(14.dp), Alignment.CenterVertically) { CircularProgressIndicator(); Text(w(R.string.fetching)) }
            }
        }
    }
    Questions()
}

@Composable
private fun Questions() {
    router.offline?.let { c -> Ask(w(R.string.offline_title, c.name), w(R.string.offline_d), w(R.string.try_anyway), leave = { router.offline = null }) { router.offline = c; router.openAnyway() } }
    router.platformAsk?.let { v ->
        Ask(w(R.string.platform_ask, v.address), if (book.platform.id.isEmpty()) w(R.string.platform_ask_d) else w(R.string.platform_ask_replace, book.platform.name),
            w(R.string.platform_use), leave = { router.platformAsk = null }) { router.usePlatform(v) }
    }
    router.linkAsk?.let { v -> Ask(w(R.string.link_ask, numberText(v.number)), w(R.string.link_ask_d), w(R.string.connect), leave = { router.linkAsk = null }) { router.open(v) } }
    if (router.say.isNotEmpty()) Ask(router.say, leave = { router.say = "" })
}
