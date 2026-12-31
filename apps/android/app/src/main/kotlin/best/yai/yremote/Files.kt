// The kit's files page in this app: its words (apps/locales), where downloads go.
package best.yai.yremote

import android.os.Environment
import best.yai.yremote.files.FilesWord
import best.yai.yremote.files.RemoteFiles
import best.yai.yremote.screen.RemoteSession
import java.io.File

fun remoteFiles(s: RemoteSession) = RemoteFiles(app, s, { x, a -> w(filesWord(x), *a) },
    File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), "YRemote"), app.getSharedPreferences("app", 0), auto.folder)

private fun filesWord(w: FilesWord) = when (w) {
    FilesWord.OK -> R.string.ok
    FilesWord.CANCEL -> R.string.cancel
    FilesWord.DONE -> R.string.done
    FilesWord.RETRY -> R.string.retry
    FilesWord.BACK -> R.string.back
    FilesWord.MENU -> R.string.menu
    FilesWord.FILES_NOT_GRANTED -> R.string.files_not_granted
    FilesWord.NOT_GRANTED_D -> R.string.not_granted_d
    FilesWord.PLACES -> R.string.places
    FilesWord.DISKS -> R.string.disks
    FilesWord.PLACE_HOME -> R.string.place_home
    FilesWord.PLACE_DESKTOP -> R.string.place_desktop
    FilesWord.PLACE_DOCUMENTS -> R.string.place_documents
    FilesWord.PLACE_DOWNLOADS -> R.string.place_downloads
    FilesWord.ROOM -> R.string.room
    FilesWord.FOLDER_EMPTY -> R.string.folder_empty
    FilesWord.LEFT_OUT -> R.string.left_out
    FilesWord.HIDDEN -> R.string.hidden
    FilesWord.RELOAD -> R.string.reload
    FilesWord.SELECT -> R.string.select
    FilesWord.SELECT_N -> R.string.select_n
    FilesWord.NEW_FOLDER -> R.string.new_folder
    FilesWord.RENAME -> R.string.rename
    FilesWord.NAME -> R.string.name
    FilesWord.TRASH -> R.string.trash
    FilesWord.TRASH_ASK -> R.string.trash_ask
    FilesWord.TRASH_FAILED -> R.string.trash_failed
    FilesWord.DOWNLOAD -> R.string.download
    FilesWord.UPLOAD -> R.string.upload
    FilesWord.UPLOAD_FILES -> R.string.upload_files
    FilesWord.UPLOAD_PHOTOS -> R.string.upload_photos
    FilesWord.TRANSFERS -> R.string.transfers
    FilesWord.TRANSFERS_EMPTY -> R.string.transfers_empty
    FilesWord.TRANSFERS_CLEAR -> R.string.transfers_clear
    FilesWord.TRANSFERS_WHERE -> R.string.transfers_where_android
    FilesWord.PAUSE -> R.string.pause
    FilesWord.RESUME -> R.string.resume
    FilesWord.SHOW -> R.string.show
    FilesWord.SHARE -> R.string.share
    FilesWord.TK_WAITING -> R.string.tk_waiting
    FilesWord.TK_PAUSED -> R.string.tk_paused
    FilesWord.TK_LOCKED -> R.string.tk_locked
    FilesWord.TK_LOST -> R.string.tk_lost
    FilesWord.TK_DONE -> R.string.tk_done
    FilesWord.TK_STOPPED -> R.string.tk_stopped
    FilesWord.TK_SOME_FAILED -> R.string.tk_some_failed
    FilesWord.TK_FAILED -> R.string.tk_failed
    FilesWord.TK_ASK -> R.string.tk_ask
    FilesWord.TK_OVER -> R.string.tk_over
    FilesWord.TK_BOTH -> R.string.tk_both
    FilesWord.TK_SKIP -> R.string.tk_skip
    FilesWord.FILES_FULL -> R.string.files_full
    FilesWord.FS_NOENT -> R.string.fs_noent
    FilesWord.FS_DENIED -> R.string.fs_denied
    FilesWord.FS_EXISTS -> R.string.fs_exists
    FilesWord.FS_LINK -> R.string.fs_link
    FilesWord.FS_KIND -> R.string.fs_kind
    FilesWord.FS_NAME -> R.string.fs_name
    FilesWord.FS_FULL -> R.string.fs_full
    FilesWord.FS_NOTRASH -> R.string.fs_notrash
    FilesWord.FS_BUSY -> R.string.fs_busy
    FilesWord.FS_LOCKED -> R.string.fs_locked
    FilesWord.FS_REFUSED -> R.string.fs_refused
    FilesWord.FS_SLOW -> R.string.fs_slow
    FilesWord.FS_UNAVAILABLE -> R.string.fs_unavailable
    FilesWord.FS_LOST -> R.string.fs_lost
    FilesWord.FS_IO -> R.string.fs_io
    FilesWord.TW_BAD -> R.string.tw_bad
    FilesWord.TW_CHANGED -> R.string.tw_changed
    FilesWord.TW_MANY -> R.string.tw_many
}
