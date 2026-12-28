// Made by tools/gen-phone-words.py from apps/locales: change it there
import Foundation

enum W {
    private static func s(_ k: String) -> String { NSLocalizedString(k, comment: "") }
    private static func s(_ k: String, _ a: String...) -> String { String(format: s(k), arguments: a) }
    static var cancel: String { s("cancel") }
    static var ok: String { s("ok") }
    static var done: String { s("done") }
    static var save: String { s("save") }
    static var search: String { s("search") }
    static var scan: String { s("scan") }
    static var newConnection: String { s("new-connection") }
    static var settings: String { s("settings") }
    static var grpSaved: String { s("grp-saved") }
    static var grpRecent: String { s("grp-recent") }
    static var grpAccount: String { s("grp-account") }
    static var stOnline: String { s("st-online") }
    static var stOffline: String { s("st-offline") }
    static func lastAt(_ when: String) -> String { s("last-at", when) }
    static var lastNow: String { s("last-now") }
    static var devicesMore: String { s("devices-more") }
    static var homeEmpty: String { s("home-empty") }
    static var homeEmptyD: String { s("home-empty-d") }
    static var homeLogin: String { s("home-login") }
    static var noMatch: String { s("no-match") }
    static var starAdd: String { s("star-add") }
    static var starRemove: String { s("star-remove") }
    static var cardsFull: String { s("cards-full") }
    static var rename: String { s("rename") }
    static var renameD: String { s("rename-d") }
    static var forget: String { s("forget") }
    static var forgetCreds: String { s("forget-creds") }
    static var copyTarget: String { s("copy-target") }
    static var openFiles: String { s("open-files") }
    static var openTerm: String { s("open-term") }
    static func offlineTitle(_ name: String) -> String { s("offline-title", name) }
    static var offlineD: String { s("offline-d") }
    static var tryAnyway: String { s("try-anyway") }
    static var enter: String { s("enter") }
    static var more: String { s("more") }
    static var number: String { s("number") }
    static var address: String { s("address") }
    static var system: String { s("system") }
    static var last: String { s("last") }
    static var pick: String { s("pick") }
    static var pickD: String { s("pick-d") }
    static var target: String { s("target") }
    static var targetHint: String { s("target-hint") }
    static var targetBad: String { s("target-bad") }
    static var code: String { s("code") }
    static var codeNote: String { s("code-note") }
    static var codeSaved: String { s("code-saved") }
    static var key: String { s("key") }
    static var keyNote: String { s("key-note") }
    static var password: String { s("password") }
    static var passwordNote: String { s("password-note") }
    static var remember: String { s("remember") }
    static var connect: String { s("connect") }
    static var pasteLink: String { s("paste-link") }
    static var platform: String { s("platform") }
    static var platformAddress: String { s("platform-address") }
    static var platformHint: String { s("platform-hint") }
    static var platformD: String { s("platform-d") }
    static var platformUse: String { s("platform-use") }
    static var platformRemove: String { s("platform-remove") }
    static var platformRemoveD: String { s("platform-remove-d") }
    static var platformNeed: String { s("platform-need") }
    static func platformAsk(_ address: String) -> String { s("platform-ask", address) }
    static var platformAskD: String { s("platform-ask-d") }
    static func platformAskReplace(_ old: String) -> String { s("platform-ask-replace", old) }
    static var platformUnknown: String { s("platform-unknown") }
    static var fetching: String { s("fetching") }
    static var pfAddress: String { s("pf-address") }
    static var pfOther: String { s("pf-other") }
    static var pfModel: String { s("pf-model") }
    static var pfId: String { s("pf-id") }
    static func pfNet(_ why: String) -> String { s("pf-net", why) }
    static var account: String { s("account") }
    static var accountD: String { s("account-d") }
    static var loginName: String { s("login-name") }
    static var loginPassword: String { s("login-password") }
    static var login: String { s("login") }
    static var loginLink: String { s("login-link") }
    static func loginLinkD(_ code: String) -> String { s("login-link-d", code) }
    static var loginLinkOpen: String { s("login-link-open") }
    static var loggingIn: String { s("logging-in") }
    static var loginFailed: String { s("login-failed") }
    static var logout: String { s("logout") }
    static var clearLocal: String { s("clear-local") }
    static var clearLocalD: String { s("clear-local-d") }
    static var clear: String { s("clear") }
    static var version: String { s("version") }
    static var licenses: String { s("licenses") }
    static var scanHint: String { s("scan-hint") }
    static var scanWhere: String { s("scan-where") }
    static var scanPhoto: String { s("scan-photo") }
    static var scanNotOurs: String { s("scan-not-ours") }
    static var scanNone: String { s("scan-none") }
    static var scanNoCamera: String { s("scan-no-camera") }
    static var scanDenied: String { s("scan-denied") }
    static var openSettings: String { s("open-settings") }
    static func linkAsk(_ number: String) -> String { s("link-ask", number) }
    static var linkAskD: String { s("link-ask-d") }
    static func connecting(_ name: String) -> String { s("connecting", name) }
    static func reconnecting(_ name: String) -> String { s("reconnecting", name) }
    static func asking(_ name: String) -> String { s("asking", name) }
    static var askingD: String { s("asking-d") }
    static func ended(_ name: String) -> String { s("ended", name) }
    static func refused(_ name: String) -> String { s("refused", name) }
    static func failed(_ name: String) -> String { s("failed", name) }
    static var late: String { s("late") }
    static var `again`: String { s("again") }
    static var back: String { s("back") }
    static var whyPassword: String { s("why-password") }
    static var whyRefused: String { s("why-refused") }
    static var whyScreen: String { s("why-screen") }
    static var whyLocked: String { s("why-locked") }
    static var whyUpdate: String { s("why-update") }
    static var whyImpostor: String { s("why-impostor") }
    static var whyCodec: String { s("why-codec") }
    static var whyEncoder: String { s("why-encoder") }
    static var whyHello: String { s("why-hello") }
    static var whyEnded: String { s("why-ended") }
    static var whyBad: String { s("why-bad") }
    static func whyCapture(_ why: String) -> String { s("why-capture", why) }
    static var keyboard: String { s("keyboard") }
    static var touchPad: String { s("touch-pad") }
    static var touchDirect: String { s("touch-direct") }
    static var whole: String { s("whole") }
    static var sendClip: String { s("send-clip") }
    static var quality: String { s("quality") }
    static var qSmooth: String { s("q-smooth") }
    static var qSharp: String { s("q-sharp") }
    static var qOriginal: String { s("q-original") }
    static func displayN(_ n: String) -> String { s("display-n", n) }
    static var figures: String { s("figures") }
    static var sas: String { s("sas") }
    static var disconnect: String { s("disconnect") }
    static var picture: String { s("picture") }
    static var viewOnly: String { s("view-only") }
    static var menu: String { s("menu") }
    static var allWindows: String { s("all-windows") }
    static var showDesktop: String { s("show-desktop") }
    static var rotate: String { s("rotate") }
    static var sound: String { s("sound") }
    static var lookOnly: String { s("look-only") }
    static var larger: String { s("larger") }
    static var touch: String { s("touch") }
    static var speed: String { s("speed") }
    static var mouseKeys: String { s("mouse-keys") }
    static var mouseLeft: String { s("mouse-left") }
    static var mouseMiddle: String { s("mouse-middle") }
    static var mouseRight: String { s("mouse-right") }
    static var padHint: String { s("pad-hint") }
    static var padHintTwo: String { s("pad-hint-two") }
    static var padHintPicture: String { s("pad-hint-picture") }
    static var boardTyping: String { s("board-typing") }
    static var boardShortcuts: String { s("board-shortcuts") }
    static var boardKeys: String { s("board-keys") }
    static var boardHide: String { s("board-hide") }
    static var scCopy: String { s("sc-copy") }
    static var scPaste: String { s("sc-paste") }
    static var scCut: String { s("sc-cut") }
    static var scUndo: String { s("sc-undo") }
    static var scRedo: String { s("sc-redo") }
    static var scAll: String { s("sc-all") }
    static var scSave: String { s("sc-save") }
    static var scFind: String { s("sc-find") }
    static var scSwitch: String { s("sc-switch") }
    static var scWindows: String { s("sc-windows") }
    static var scDesktop: String { s("sc-desktop") }
    static var scTabNew: String { s("sc-tab-new") }
    static var scClose: String { s("sc-close") }
    static var scQuit: String { s("sc-quit") }
    static var scFull: String { s("sc-full") }
    static var scReload: String { s("sc-reload") }
    static var scShot: String { s("sc-shot") }
    static var scTasks: String { s("sc-tasks") }
    static var scStart: String { s("sc-start") }
    static var scInput: String { s("sc-input") }
    static var scTasksMac: String { s("sc-tasks-mac") }
    static var scStartMac: String { s("sc-start-mac") }
    static var keyMap: String { s("key-map") }
    static var kmAuto: String { s("km-auto") }
    static var kmCtrlCmd: String { s("km-ctrl-cmd") }
    static var kmAltCmd: String { s("km-alt-cmd") }
    static var kmPhysical: String { s("km-physical") }
    static var typing: String { s("typing") }
    static var typingD: String { s("typing-d") }
    static var resolution: String { s("resolution") }
    static var resOwn: String { s("res-own") }
    static func resFit(_ size: String) -> String { s("res-fit", size) }
    static var display: String { s("display") }
    static var tasksGoing: String { s("tasks-going") }
    static var tasksGoingD: String { s("tasks-going-d") }
    static var files: String { s("files") }
    static var filesNotGranted: String { s("files-not-granted") }
    static var termNotGranted: String { s("term-not-granted") }
    static var notGrantedD: String { s("not-granted-d") }
    static var placeHome: String { s("place-home") }
    static var placeDesktop: String { s("place-desktop") }
    static var placeDocuments: String { s("place-documents") }
    static var placeDownloads: String { s("place-downloads") }
    static var places: String { s("places") }
    static var disks: String { s("disks") }
    static func room(_ room: String) -> String { s("room", room) }
    static var folderEmpty: String { s("folder-empty") }
    static func leftOut(_ n: String) -> String { s("left-out", n) }
    static var hidden: String { s("hidden") }
    static var select: String { s("select") }
    static func selectN(_ n: String) -> String { s("select-n", n) }
    static var download: String { s("download") }
    static var upload: String { s("upload") }
    static var uploadFiles: String { s("upload-files") }
    static var uploadPhotos: String { s("upload-photos") }
    static var newFolder: String { s("new-folder") }
    static var name: String { s("name") }
    static var trash: String { s("trash") }
    static func trashAsk(_ n: String) -> String { s("trash-ask", n) }
    static func trashFailed(_ n: String, _ why: String) -> String { s("trash-failed", n, why) }
    static var reload: String { s("reload") }
    static var retry: String { s("retry") }
    static var filesFull: String { s("files-full") }
    static var fsNoent: String { s("fs-noent") }
    static var fsDenied: String { s("fs-denied") }
    static var fsExists: String { s("fs-exists") }
    static var fsLink: String { s("fs-link") }
    static var fsKind: String { s("fs-kind") }
    static var fsName: String { s("fs-name") }
    static var fsFull: String { s("fs-full") }
    static var fsNotrash: String { s("fs-notrash") }
    static var fsBusy: String { s("fs-busy") }
    static var fsLocked: String { s("fs-locked") }
    static var fsRefused: String { s("fs-refused") }
    static var fsSlow: String { s("fs-slow") }
    static var fsUnavailable: String { s("fs-unavailable") }
    static var fsLost: String { s("fs-lost") }
    static var fsIo: String { s("fs-io") }
    static var twBad: String { s("tw-bad") }
    static var twChanged: String { s("tw-changed") }
    static var twMany: String { s("tw-many") }
    static var transfers: String { s("transfers") }
    static var transfersEmpty: String { s("transfers-empty") }
    static var transfersWhere: String { s("transfers-where") }
    static var transfersWhereAndroid: String { s("transfers-where-android") }
    static var transfersClear: String { s("transfers-clear") }
    static var tkWaiting: String { s("tk-waiting") }
    static var tkPaused: String { s("tk-paused") }
    static var tkLocked: String { s("tk-locked") }
    static var tkLost: String { s("tk-lost") }
    static var tkDone: String { s("tk-done") }
    static var tkStopped: String { s("tk-stopped") }
    static func tkFailed(_ why: String) -> String { s("tk-failed", why) }
    static func tkSomeFailed(_ n: String) -> String { s("tk-some-failed", n) }
    static func tkAsk(_ n: String) -> String { s("tk-ask", n) }
    static var tkOver: String { s("tk-over") }
    static var tkBoth: String { s("tk-both") }
    static var tkSkip: String { s("tk-skip") }
    static var pause: String { s("pause") }
    static var resume: String { s("resume") }
    static var share: String { s("share") }
    static var show: String { s("show") }
    static var term: String { s("term") }
    static func termN(_ n: String) -> String { s("term-n", n) }
    static var termNew: String { s("term-new") }
    static var termClose: String { s("term-close") }
    static func termEnded(_ status: String) -> String { s("term-ended", status) }
    static var termNoStart: String { s("term-no-start") }
    static var termMany: String { s("term-many") }
    static var termGone: String { s("term-gone") }
    static var termLocked: String { s("term-locked") }
    static func termPasteAsk(_ n: String) -> String { s("term-paste-ask", n) }
    static var termPasteD: String { s("term-paste-d") }
    static var paste: String { s("paste") }
}
