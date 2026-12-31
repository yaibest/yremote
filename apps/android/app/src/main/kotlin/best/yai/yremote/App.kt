// The process and its one activity: the book of computers and what is shown live as long as the process, whatever the
// system makes of the activity.
package best.yai.yremote

import android.app.Application
import android.content.Intent
import android.media.AudioManager
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.core.content.edit
import best.yai.yremote.files.RemoteFiles
import java.io.File
import java.util.UUID

class App : Application() {
    override fun onCreate() {
        super.onCreate()
        app = this
    }
}

lateinit var app: App
    private set
lateinit var book: Book
    private set
val router by lazy { Router() }
var auto = Auto(null)
    private set
lateinit var habits: Habits
    private set

/** A word of apps/locales (res/values/words.xml). */
fun w(id: Int, vararg a: Any): String = if (a.isEmpty()) app.getString(id) else app.getString(id, *a)

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        volumeControlStream = AudioManager.STREAM_MUSIC
        start(intent)
        if (savedInstanceState == null) handle(intent)
        setContent { Root() }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        handle(intent)
    }

    private fun handle(i: Intent) { i.dataString?.let { router.link(it) } }

    /** Once a process. (tests: fresh: a data folder of its own, empty) */
    private fun start(i: Intent) {
        if (begun) return
        begun = true
        val a = i.takeIf { BuildConfig.LAB }
        RemoteFiles.uploads(this).deleteRecursively()          // (copies a run before this one did not get to send)
        val fresh = File(cacheDir, "fresh")
        fresh.deleteRecursively()
        book = Book(if (a?.hasExtra("fresh") == true) File(fresh, UUID.randomUUID().toString()) else File(noBackupFilesDir, "yremote"))
        auto = Auto(a)
        val own = getSharedPreferences(if (a?.hasExtra("fresh") == true || auto.on) "habits-lab" else "habits", MODE_PRIVATE)
        if (a?.hasExtra("fresh") == true) own.edit(commit = true) { clear() }
        habits = Habits(own)
    }
    private companion object { var begun = false }
}
