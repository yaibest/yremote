// The book of computers in the engine (src/main/c/book_jni.c; libyremote viewer/book.h) for Kotlin: as the kit's Engine, text
// as UTF-8 bytes, what has many fields as JSON, every call on the main thread. Its news is Engine.news(0).
package best.yai.yremote

object BookEngine {
    external fun open(dir: ByteArray, name: ByteArray)
    external fun list(): ByteArray?
    external fun platform(): ByteArray?
    external fun platformUse(address: ByteArray, id: ByteArray)
    external fun platformClear()
    external fun account(): ByteArray?
    external fun login(login: ByteArray, password: ByteArray)
    const val LINK = 0; const val LINK_STOP = 1; const val LOGOUT = 2; const val REFRESH = 3
    external fun accountDo(what: Int)
    external fun save(target: ByteArray, name: ByteArray, on: Boolean): Boolean
    external fun rename(target: ByteArray, note: ByteArray)
    external fun forget(target: ByteArray)
    external fun clear()
    external fun reached(target: ByteArray, name: ByteArray, os: Int, path: Int)
    external fun target(typed: ByteArray): ByteArray
    external fun numberText(n: Long): ByteArray
    external fun invite(text: ByteArray): ByteArray?
    /** a session's handle, for Engine; why[0]: why it could not begin, when 0 comes back */
    external fun connect(key: Long, target: ByteArray, secret: ByteArray, password: ByteArray, name: ByteArray, touch: Int, sound: Boolean, toolsOnly: Boolean, why: Array<ByteArray?>): Long

    // the engine's numbers (libyremote viewer/book.h, viewer/account.h, os/tree.h), beside the kit's Yr
    const val ON_YES = 1; const val ON_NO = 2
    const val TARGET_BAD = 0; const val TARGET_NUMBER = 1
    const val PFE_ADDRESS = 1; const val PFE_NO_MODEL = 3; const val PFE_HTTP = 4; const val PFE_NET = 5; const val BPE_ID = 20
}
