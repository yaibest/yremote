// The kit's files page in this app: its words (apps/locales).
import Foundation
import RemoteFiles
import RemoteScreen

/// (tests: -folder PATH: opened there, never in the person's own folders)
@MainActor func remoteFiles(_ s: RemoteSession) -> RemoteFiles {
    let a = ProcessInfo.processInfo.arguments, i = a.firstIndex(of: "-folder").map { $0 + 1 }
    return RemoteFiles(s, folder: i.flatMap { $0 < a.count ? a[$0] : nil }, words: filesWord)
}

private func filesWord(_ w: FilesWord) -> String {
    switch w {
    case .ok: W.ok
    case .cancel: W.cancel
    case .done: W.done
    case .retry: W.retry
    case .filesNotGranted: W.filesNotGranted
    case .notGrantedD: W.notGrantedD
    case .places: W.places
    case .disks: W.disks
    case .placeHome: W.placeHome
    case .placeDesktop: W.placeDesktop
    case .placeDocuments: W.placeDocuments
    case .placeDownloads: W.placeDownloads
    case .room(let a): W.room(a)
    case .folderEmpty: W.folderEmpty
    case .leftOut(let a): W.leftOut(a)
    case .hidden: W.hidden
    case .reload: W.reload
    case .select: W.select
    case .selectN(let a): W.selectN(a)
    case .newFolder: W.newFolder
    case .rename: W.rename
    case .name: W.name
    case .trash: W.trash
    case .trashAsk(let a): W.trashAsk(a)
    case .trashFailed(let a, let b): W.trashFailed(a, b)
    case .download: W.download
    case .upload: W.upload
    case .uploadFiles: W.uploadFiles
    case .uploadPhotos: W.uploadPhotos
    case .transfers: W.transfers
    case .transfersEmpty: W.transfersEmpty
    case .transfersClear: W.transfersClear
    case .transfersWhere: W.transfersWhere
    case .pause: W.pause
    case .resume: W.resume
    case .show: W.show
    case .tkWaiting: W.tkWaiting
    case .tkPaused: W.tkPaused
    case .tkLocked: W.tkLocked
    case .tkLost: W.tkLost
    case .tkDone: W.tkDone
    case .tkStopped: W.tkStopped
    case .tkSomeFailed(let a): W.tkSomeFailed(a)
    case .tkFailed(let a): W.tkFailed(a)
    case .tkAsk(let a): W.tkAsk(a)
    case .tkOver: W.tkOver
    case .tkBoth: W.tkBoth
    case .tkSkip: W.tkSkip
    case .filesFull: W.filesFull
    case .fsNoent: W.fsNoent
    case .fsDenied: W.fsDenied
    case .fsExists: W.fsExists
    case .fsLink: W.fsLink
    case .fsKind: W.fsKind
    case .fsName: W.fsName
    case .fsFull: W.fsFull
    case .fsNotrash: W.fsNotrash
    case .fsBusy: W.fsBusy
    case .fsLocked: W.fsLocked
    case .fsRefused: W.fsRefused
    case .fsSlow: W.fsSlow
    case .fsUnavailable: W.fsUnavailable
    case .fsLost: W.fsLost
    case .fsIo: W.fsIo
    case .twBad: W.twBad
    case .twChanged: W.twChanged
    case .twMany: W.twMany
    }
}
