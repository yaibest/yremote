// Direct keys and access passwords, on this device only (never in a backup), each by the computer it is for: sealed with
// AES-GCM under a key that lives in the Android Keystore and never leaves it.
package best.yai.yremote

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import best.yai.yremote.screen.quietly
import java.io.File
import java.security.KeyStore
import java.security.MessageDigest
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

class Secrets(private val dir: File) {
    enum class Kind { KEY, PASSWORD }

    private fun file(k: Kind, target: String) =
        File(dir, MessageDigest.getInstance("SHA-256").digest("${k.name}:$target".toByteArray()).joinToString("") { "%02x".format(it) })

    private fun sealer(): SecretKey {
        val ks = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (ks.getKey(ALIAS, null) as? SecretKey)?.let { return it }
        val g = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
        g.init(KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).setKeySize(256).build())
        return g.generateKey()
    }

    /** "": forgotten. One that cannot be sealed is not kept: it is asked for again. */
    fun put(k: Kind, target: String, value: String) {
        val f = file(k, target)
        f.delete()
        if (value.isEmpty()) return
        quietly {
            dir.mkdirs()
            val c = Cipher.getInstance("AES/GCM/NoPadding")
            c.init(Cipher.ENCRYPT_MODE, sealer())
            val tmp = File(dir, "tmp")
            tmp.writeBytes(byteArrayOf(c.iv.size.toByte()) + c.iv + c.doFinal(value.toByteArray()))
            tmp.renameTo(f)          // (written whole, then renamed: never a half file)
        }
    }
    fun get(k: Kind, target: String): String {
        val f = file(k, target)
        if (!f.exists() || f.length() > MAX) return ""
        return runCatching {
            val b = f.readBytes()
            val n = b[0].toInt()
            val c = Cipher.getInstance("AES/GCM/NoPadding")
            c.init(Cipher.DECRYPT_MODE, sealer(), GCMParameterSpec(128, b, 1, n))
            String(c.doFinal(b, 1 + n, b.size - 1 - n))
        }.getOrDefault("")
    }
    fun has(target: String) = Kind.entries.any { file(it, target).exists() }
    fun forget(target: String) { for (k in Kind.entries) file(k, target).delete() }
    fun clear() { dir.deleteRecursively() }

    private companion object {
        const val ALIAS = "best.yai.yremote.secrets"
        const val MAX = 4096L        // a secret's most bytes
    }
}
