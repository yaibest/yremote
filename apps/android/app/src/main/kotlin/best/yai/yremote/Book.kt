// The device's computers, its platform and account: the engine's yr_book (libyremote viewer/book.h) for Compose. The main
// thread's; no rule of its own.
package best.yai.yremote

import android.os.Build
import android.os.Looper
import android.provider.Settings
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.os.HandlerCompat
import best.yai.yremote.engine.Engine
import best.yai.yremote.engine.Yr
import best.yai.yremote.screen.RemoteSession
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.atomic.AtomicBoolean

data class Computer(val target: String, val name: String, val sub: String, val group: Int, val online: Int, val os: Int, val saved: Boolean, val paired: Boolean,
                    val last: Long, val number: Boolean)
data class Platform(val id: String = "", val name: String = "", val address: String = "", val busy: Boolean = false, val why: Int = 0, val text: String = "")
data class Account(val number: Long = 0, val login: String = "", val busy: Boolean = false, val linking: Boolean = false, val url: String = "",
                   val code: String = "", val why: Int = 0, val text: String = "")

/** A computer's QR code or link (proto/invite.h). */
data class Invite(val number: Long, val code: String, val platform: String, val address: String)
fun invite(text: String): Invite? =
    BookEngine.invite(text.toByteArray())?.let { o(it) }?.let { Invite(it.getLong("number"), it.getString("code"), it.getString("platform"), it.getString("address")) }

fun o(b: ByteArray?) = JSONObject(if (b == null) "{}" else String(b))
inline fun <T> JSONArray.map(f: (JSONObject) -> T) = List(length()) { f(getJSONObject(it)) }
fun numberText(n: Long) = String(BookEngine.numberText(n))

class Book(dir: File) : Engine.Ear {
    var computers by mutableStateOf(listOf<Computer>()); private set
    var more by mutableStateOf(false); private set
    var platform by mutableStateOf(Platform()); private set
    var account by mutableStateOf(Account()); private set
    val secrets = Secrets(File(dir, "secrets"))
    /** What this device is called to the other computers. */
    private val name = (if (Build.VERSION.SDK_INT >= 25) Settings.Global.getString(app.contentResolver, Settings.Global.DEVICE_NAME) else null) ?: Build.MODEL
    private val main = HandlerCompat.createAsync(Looper.getMainLooper())
    private val due = AtomicBoolean()

    init {
        dir.mkdirs()
        Engine.ears[0] = this
        Engine.start()
        BookEngine.open(dir.path.toByteArray(), name.toByteArray())
        look()
    }

    override fun news() { if (due.compareAndSet(false, true)) main.post { due.set(false); look() } }

    private fun look() {
        val l = o(BookEngine.list())
        more = l.optBoolean("more")
        computers = l.getJSONArray("list").map {
            Computer(it.getString("target"), it.getString("name"), it.getString("sub"), it.getInt("group"), it.getInt("online"), it.getInt("os"), it.getBoolean("saved"),
                it.getBoolean("paired"), it.getLong("last"), it.getBoolean("number"))
        }
        val p = o(BookEngine.platform())
        val was = platform
        platform = Platform(p.getString("id"), p.getString("name"), p.getString("address"), p.getBoolean("busy"), p.getInt("why"), p.getString("text"))
        val a = o(BookEngine.account())
        account = Account(a.getLong("account"), a.getString("login"), a.getBoolean("busy"), a.getBoolean("linking"), a.getString("url"), a.getString("code"),
            a.getInt("why"), a.getString("text"))
        if (platform != was) main.post { router.platformNews(platform) }
    }

    // MARK: the platform and the account

    fun usePlatform(address: String, id: String = "") { BookEngine.platformUse(address.toByteArray(), id.toByteArray()); look() }
    fun removePlatform() { BookEngine.platformClear(); look() }
    fun login(name: String, password: String) { BookEngine.login(name.toByteArray(), password.toByteArray()); look() }
    fun link() { BookEngine.accountDo(BookEngine.LINK); look() }
    fun linkStop() { BookEngine.accountDo(BookEngine.LINK_STOP); look() }
    fun logout() { BookEngine.accountDo(BookEngine.LOGOUT); look() }
    fun refresh() { BookEngine.accountDo(BookEngine.REFRESH); look() }

    // MARK: the computers

    fun computer(target: String) = computers.firstOrNull { it.target == target }
    fun save(c: Computer, on: Boolean): Boolean { val ok = BookEngine.save(c.target.toByteArray(), c.name.toByteArray(), on); look(); return ok }
    fun rename(target: String, note: String) { BookEngine.rename(target.toByteArray(), note.toByteArray()); look() }
    fun forget(target: String) { BookEngine.forget(target.toByteArray()); secrets.forget(target); look() }
    fun clear() { BookEngine.clear(); secrets.clear(); look() }

    /** The engine started for it: the session's own to close. */
    fun connect(target: String, secret: String, password: String, toolsOnly: Boolean, sound: Boolean) =
        RemoteSession(app, sound, toolsOnly) { key, touch, snd, tools, why ->
            BookEngine.connect(key, target.toByteArray(), secret.toByteArray(), password.toByteArray(), name.toByteArray(), touch, snd, tools, why)
        }
    fun reached(target: String, name: String, os: Int, path: Int) { BookEngine.reached(target.toByteArray(), name.toByteArray(), os, path); look() }

    companion object {
        /** What was typed, as a target; null: not one. */
        fun target(typed: String): Pair<String, Boolean>? =
            BookEngine.target(typed.toByteArray()).let { if (it[0].toInt() == BookEngine.TARGET_BAD) null else String(it, 1, it.size - 1) to (it[0].toInt() == BookEngine.TARGET_NUMBER) }
    }
}
