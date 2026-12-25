// The other computer's files and what is being moved (libyremote viewer.h yr_viewer_fs, _put, _get, session/tasks.h) for
// SwiftUI. The rules (what goes where, what is asked, going on after a broken connection) are the engine's.
import Foundation
import RemoteScreen
import SwiftUI
import UniformTypeIdentifiers
import YRemoteEngine

struct RemoteEntry: Identifiable, Hashable {
    var id: String { name }
    let name: String, folder: Bool, link: Bool, hidden: Bool, usable: Bool, size: UInt64, date: Date?
}
struct RemotePlace: Identifiable, Hashable { var id: String { path }; let kind: UInt8, path: String, name: String, size: UInt64, room: UInt64 }
struct RemoteFolder { var entries = [RemoteEntry](), status: UInt8 = 0, loading = true, left = 0 }

struct Moving: Identifiable {
    let id: UInt32, out: Bool, state: Int32, held: UInt32, why: UInt8, name: String, dir: String, now: String
    let sources: UInt32, files: UInt32, filesAll: UInt32, bytes: UInt64, bytesAll: UInt64, failed: UInt32, conflicts: UInt32, rate: UInt32
    var going: Bool { state < Int32(YR_TK_DONE) }
    /// What was downloaded, when it is there.
    var file: URL? {
        guard !out, state == Int32(YR_TK_DONE), !dir.isEmpty else { return nil }
        let u = URL(fileURLWithPath: dir).appendingPathComponent(name)
        return FileManager.default.fileExists(atPath: u.path) ? u : nil
    }
}

@MainActor final class RemoteFiles: ObservableObject {
    @Published private(set) var places = [RemotePlace]()
    @Published private(set) var placesStatus: UInt8 = 0
    @Published private(set) var folders = [String: RemoteFolder]()
    @Published private(set) var moving = [Moving]()
    @Published var path = [String]()             // the folders gone into, whole paths
    @Published var said = ""
    let session: RemoteSession

    private enum Ask { case places, list(String), act(String, String) /* the folder, the name */ , trash(String, Int) /* the folder, which round */ }
    private var asks = [UInt32: Ask]()
    private var rounds = [Int: (left: Int, failed: Int, why: UInt8)](), round = 0
    private var lent = [UInt32: [() -> Void]]()   // what a task's end gives back: a file's access, a copy made for it

    nonisolated static let uploads = FileManager.default.temporaryDirectory.appendingPathComponent("uploads", isDirectory: true)
    static let downloads = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]

    init(_ s: RemoteSession) {
        session = s
        s.onFiles = { [weak self] r in self?.answer(r) }
        s.onTasks = { [weak self] in self?.look() }
        let args = ProcessInfo.processInfo.arguments       // (tests: -folder PATH: opened there, never in the person's own folders)
        if let i = args.firstIndex(of: "-folder"), i + 1 < args.count { path = [args[i + 1]] }
    }

    // MARK: looking around

    func loadPlaces() {
        guard places.isEmpty, let v = session.viewer else { return }
        let r = yr_viewer_fs(v, UInt8(YR_FS_PLACES), "", nil)
        if r != 0 { asks[r] = .places } else { placesStatus = UInt8(YR_FS_BUSY) }
    }
    func load(_ dir: String) {
        guard let v = session.viewer else { return }
        let r = yr_viewer_fs(v, UInt8(YR_FS_LIST), dir, nil)
        var f = folders[dir] ?? RemoteFolder()
        f.loading = r != 0
        if r == 0 { f.status = UInt8(YR_FS_BUSY) } else { asks[r] = .list(dir); fresh.insert(r) }
        folders[dir] = f
    }
    private var fresh = Set<UInt32>()            // a listing whose first part has not come
    /// The connection is back: what is there now.
    func again() {
        asks.removeAll()
        fresh.removeAll()
        if places.isEmpty { loadPlaces() }
        if let d = path.last { load(d) }
        look()
    }

    private func answer(_ r: yr_fs_reply) {
        guard r.status != UInt8(YR_FS_SLOW), let a = asks[r.req] else { return }
        var r = r, at = 0
        if !r.more { asks[r.req] = nil }
        switch a {
        case .places:
            var p = yr_fs_place(), got = [RemotePlace]()
            while r.status == 0, yr_fs_place_next(&r, &at, &p) { got.append(RemotePlace(kind: p.kind, path: text(p.path, p.path_len), name: text(p.name, p.name_len), size: p.size, room: p.room)) }
            places = got
            placesStatus = r.status
        case .list(let dir):
            var f = folders[dir] ?? RemoteFolder()
            if fresh.remove(r.req) != nil { f.entries = []; f.left = 0 }
            f.status = r.status
            var e = yr_fs_entry()
            f.entries.reserveCapacity(f.entries.count + Int(r.n))
            while r.status == 0, yr_fs_entry_next(&r, &at, &e) {
                let link = e.kind == UInt8(YR_FE_LINK), flags = Int(e.flags)
                f.entries.append(RemoteEntry(name: text(e.name, e.name_len), folder: e.kind == UInt8(YR_FE_DIR) || (link && flags & YR_FE_TODIR != 0),
                                             link: link, hidden: flags & YR_FE_HIDDEN != 0, usable: flags & YR_FE_BAD == 0,
                                             size: e.size, date: e.mtime > 0 ? Date(timeIntervalSince1970: TimeInterval(e.mtime)) : nil))
            }
            if !r.more {
                f.loading = false
                f.left += Int(r.left_out)
                f.entries.sort { $0.folder != $1.folder ? $0.folder : $0.name.localizedStandardCompare($1.name) == .orderedAscending }
            }
            folders[dir] = f
        case .act(let dir, let name):
            if r.status != 0 { said = "\(name): \(fsWhy(r.status))" }
            load(dir)
        case .trash(let dir, let k):
            guard var t = rounds[k] else { return }
            t.left -= 1
            if r.status != 0 { t.failed += 1; t.why = r.status }
            rounds[k] = t.left > 0 ? t : nil
            if t.left == 0 {
                if t.failed > 0 { said = W.trashFailed("\(t.failed)", fsWhy(t.why)) }
                load(dir)
            }
        }
    }
    private func text(_ p: UnsafePointer<CChar>?, _ n: Int) -> String {
        p.map { String(decoding: UnsafeRawBufferPointer(start: $0, count: n), as: UTF8.self) } ?? ""
    }

    static func join(_ dir: String, _ name: String) -> String {
        var b = [CChar](repeating: 0, count: Int(YR_FS_PATH) + 1)
        yr_fs_join(&b, b.count, dir, name)
        return String(cString: b)
    }
    static func base(_ path: String) -> String { path.withCString { String(cString: yr_fs_base($0)) } }

    // MARK: working on them

    private func act(_ op: Int, _ path: String, _ arg: String?, in dir: String, name: String) {
        guard let v = session.viewer else { return }
        let r = yr_viewer_fs(v, UInt8(op), path, arg)
        if r != 0 { asks[r] = .act(dir, name) } else { said = fsWhy(UInt8(YR_FS_BUSY)) }
    }
    func newFolder(_ dir: String, _ name: String) { act(YR_FS_MKDIR, Self.join(dir, name), nil, in: dir, name: name) }
    func rename(_ dir: String, _ name: String, to new: String) { act(YR_FS_RENAME, Self.join(dir, name), new, in: dir, name: name) }

    private var trashing: Task<Void, Never>?
    func trash(_ dir: String, _ names: [String]) {
        guard !names.isEmpty else { return }
        round += 1
        let k = round
        rounds[k] = (names.count, 0, 0)
        trashing = Task { [weak self] in          // (the engine takes a few dozen requests at once: the rest wait here)
            for n in names {
                while let s = self, s.asks.count >= 32, s.rounds[k] != nil { try? await Task.sleep(for: .milliseconds(30)) }
                guard let s = self, let v = s.session.viewer, s.rounds[k] != nil else { return }
                let r = yr_viewer_fs(v, UInt8(YR_FS_TRASH), Self.join(dir, n), nil)
                if r != 0 { s.asks[r] = .trash(dir, k) }
                else if var t = s.rounds[k] { t.left -= 1; t.failed += 1; t.why = UInt8(YR_FS_BUSY); s.rounds[k] = t }
            }
        }
    }

    // MARK: moving them

    private var tasks: OpaquePointer? { session.viewer.flatMap { yr_viewer_tasks($0) } }

    private func withPaths<R>(_ p: [String], _ body: (UnsafePointer<UnsafePointer<CChar>?>) -> R) -> R {
        let c = p.map { strdup($0) }
        defer { c.forEach { free($0) } }
        return c.map { UnsafePointer($0) }.withUnsafeBufferPointer { body($0.baseAddress!) }
    }
    func download(_ dir: String, _ names: [String]) {
        guard let v = session.viewer, !names.isEmpty else { return }
        let id = withPaths(names.map { Self.join(dir, $0) }) { yr_viewer_get(v, $0, Int32(names.count), Self.downloads.path) }
        if id == 0 { said = W.filesFull }
        look()
    }
    /// after: given back once the task ends.
    func upload(_ urls: [URL], to dir: String, after: [() -> Void]) {
        guard let v = session.viewer, !urls.isEmpty else { after.forEach { $0() }; return }
        let id = withPaths(urls.map(\.path)) { yr_viewer_put(v, $0, Int32(urls.count), dir) }
        if id == 0 { said = W.filesFull; after.forEach { $0() } } else { lent[id] = after; into[id] = dir }
        look()
    }
    private var into = [UInt32: String]()        // uploads: the folder looked at again at the end
    private var listed = Set<UInt32>()           // tasks the engine told of: one just given to it is not among its yet

    func look() {
        guard let t = tasks else { return }
        var i = [yr_task_info](repeating: yr_task_info(), count: Int(YR_TASKS_KEEP))
        let n = Int(yr_tasks_list(t, &i, Int32(i.count)))
        moving = i[..<n].reversed().map { x in
            Moving(id: x.id, out: x.out, state: x.state, held: x.held, why: x.why, name: cText(x.name), dir: cText(x.dir), now: cText(x.now), sources: x.sources,
                   files: x.files, filesAll: x.files_all, bytes: x.bytes, bytesAll: x.bytes_all, failed: x.failed, conflicts: x.conflicts, rate: x.rate)
        }
        let going = Set(moving.filter(\.going).map(\.id))
        listed.formUnion(moving.map(\.id))
        for id in lent.keys where listed.contains(id) && !going.contains(id) { lent.removeValue(forKey: id)?.forEach { $0() } }
        for id in into.keys where listed.contains(id) && !going.contains(id) { if let d = into.removeValue(forKey: id), d == path.last { load(d) } }
    }
    var busy: Bool { moving.contains(where: \.going) }
    func pause(_ m: Moving, _ on: Bool) { yr_tasks_pause(tasks, m.id, on); look() }
    func stop(_ m: Moving) { yr_tasks_stop(tasks, m.id, UInt8(YR_TW_REFUSED)); look() }
    func answer(_ m: Moving, _ how: Int) { yr_tasks_answer(tasks, m.id, UInt8(how)); look() }
    func forgetEnded() { yr_tasks_forget(tasks, 0); look() }
}

func fsWhy(_ s: UInt8) -> String {
    switch Int(s) {
    case YR_FS_NOENT: W.fsNoent
    case YR_FS_DENIED: W.fsDenied
    case YR_FS_EXISTS: W.fsExists
    case YR_FS_LINK: W.fsLink
    case YR_FS_KIND: W.fsKind
    case YR_FS_NAME: W.fsName
    case YR_FS_FULL: W.fsFull
    case YR_FS_NOTRASH: W.fsNotrash
    case YR_FS_BUSY: W.fsBusy
    case YR_FS_LOCKED: W.fsLocked
    case YR_FS_REFUSED: W.fsRefused
    case YR_FS_SLOW: W.fsSlow
    case YR_FS_UNAVAILABLE: W.fsUnavailable
    case YR_FS_LOST: W.fsLost
    default: W.fsIo
    }
}
func taskWhy(_ s: UInt8) -> String {
    switch Int(s) {
    case YR_TW_REFUSED: W.fsRefused
    case YR_TW_DENIED: W.fsDenied
    case YR_TW_LINK: W.fsLink
    case YR_TW_FULL: W.fsFull
    case YR_TW_BAD: W.twBad
    case YR_TW_NAME: W.fsName
    case YR_TW_KIND: W.fsKind
    case YR_TW_GONE: W.fsNoent
    case YR_TW_CHANGED: W.twChanged
    case YR_TW_MANY: W.twMany
    default: W.fsIo
    }
}

/// A picture or a film from Photos, copied to where it is sent from.
struct PickedMedia: Transferable {
    let url: URL
    static var transferRepresentation: some TransferRepresentation {
        FileRepresentation(importedContentType: .item) { got in
            let d = RemoteFiles.uploads.appendingPathComponent(UUID().uuidString, isDirectory: true)
            try FileManager.default.createDirectory(at: d, withIntermediateDirectories: true)
            let to = d.appendingPathComponent(got.file.lastPathComponent)
            try FileManager.default.copyItem(at: got.file, to: to)
            return PickedMedia(url: to)
        }
    }
}
