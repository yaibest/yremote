// The other computer's folders on a phone's screen: gone into one by one, things picked and brought here, or sent there.
import PhotosUI
import QuickLook
import RemoteScreen
import SwiftUI
import YRemoteEngine

struct FilesPage: View {
    @ObservedObject var files: RemoteFiles
    @ObservedObject var session: RemoteSession
    let name: String
    let close: () -> Void
    @State private var transfers = false

    var body: some View {
        NavigationStack(path: $files.path) {
            Group {
                if session.state == .live, !session.files {
                    ContentUnavailableView(W.filesNotGranted, systemImage: "folder.badge.questionmark", description: Text(W.notGrantedD))
                } else { places }
            }
            .navigationTitle(name)
            .navigationBarTitleDisplayMode(.inline)
            .toolbar { bar }
            .navigationDestination(for: String.self) { FolderView(files: files, dir: $0).toolbar { bar } }
        }
        .sheet(isPresented: $transfers) { TransfersSheet(files: files) }
        .alert(files.said, isPresented: .init(get: { !files.said.isEmpty && !transfers }, set: { if !$0 { files.said = "" } })) { Button(W.ok) {} }
        .onChange(of: session.state, initial: true) { old, s in if s == .live { files.again() } }
        .onChange(of: session.files) { _, on in if on { files.again() } }
    }

    @ToolbarContentBuilder private var bar: some ToolbarContent {
        ToolbarItem(placement: .topBarTrailing) {
            Button { transfers = true } label: {
                let n = files.moving.filter(\.going).count
                Image(systemName: n > 0 ? "arrow.up.arrow.down.circle.fill" : "arrow.up.arrow.down.circle").symbolEffect(.pulse, isActive: n > 0)
            }
            .accessibilityLabel(W.transfers).accessibilityIdentifier("transfers")
        }
        ToolbarItem(placement: .topBarTrailing) { Button(W.done, action: close).accessibilityIdentifier("close-tool") }
    }

    private var places: some View {
        List {
            let near = files.places.filter { $0.kind != UInt8(YR_PLACE_DISK) }, disks = files.places.filter { $0.kind == UInt8(YR_PLACE_DISK) }
            if !near.isEmpty {
                Section(W.places) {
                    ForEach(near) { p in NavigationLink(value: p.path) { Label(Self.title(p), systemImage: Self.icon(p.kind)) }.accessibilityIdentifier("place-\(p.kind)") }
                }
            }
            if !disks.isEmpty {
                Section(W.disks) {
                    ForEach(disks) { p in
                        NavigationLink(value: p.path) {
                            Label {
                                VStack(alignment: .leading) {
                                    Text(p.name.isEmpty ? p.path : p.name)
                                    if p.size > 0 { Text(W.room(bytes(p.room))).font(.footnote).foregroundStyle(.secondary) }
                                }
                            } icon: { Image(systemName: "internaldrive") }
                        }
                    }
                }
            }
        }
        .overlay {
            if files.places.isEmpty {
                if files.placesStatus != 0 {
                    ContentUnavailableView { Label(fsWhy(files.placesStatus), systemImage: "exclamationmark.triangle") } actions: { Button(W.retry) { files.loadPlaces() } }
                } else { ProgressView() }
            }
        }
    }
    static func title(_ p: RemotePlace) -> String {
        switch Int(p.kind) {
        case YR_PLACE_HOME: W.placeHome
        case YR_PLACE_DESKTOP: W.placeDesktop
        case YR_PLACE_DOCUMENTS: W.placeDocuments
        case YR_PLACE_DOWNLOADS: W.placeDownloads
        default: p.name.isEmpty ? p.path : p.name
        }
    }
    private static func icon(_ k: UInt8) -> String {
        switch Int(k) { case YR_PLACE_HOME: "house"; case YR_PLACE_DESKTOP: "menubar.dock.rectangle"; case YR_PLACE_DOCUMENTS: "doc"; default: "arrow.down.circle" }
    }
}

func bytes(_ n: UInt64) -> String { Int64(clamping: n).formatted(.byteCount(style: .file, spellsOutZero: false)) }

struct FolderView: View {
    @ObservedObject var files: RemoteFiles
    let dir: String
    @AppStorage("hidden-files") private var hidden = false
    @State private var editing = EditMode.inactive
    @State private var picked = Set<String>()
    @State private var asking: Asking?
    @State private var word = ""
    @State private var trash = [String]()
    @State private var fromFiles = false
    @State private var fromPhotos = false
    @State private var media = [PhotosPickerItem]()
    private enum Asking: Identifiable { case folder, rename(String); var id: String { switch self { case .folder: ""; case .rename(let n): n } } }

    private var folder: RemoteFolder { files.folders[dir] ?? RemoteFolder() }

    var body: some View {
        let shown = folder.entries.filter { hidden || !$0.hidden }
        List(selection: $picked) {
            ForEach(shown) { e in row(e).selectionDisabled(!e.usable) }
            if folder.left > 0 { Text(W.leftOut("\(folder.left)")).font(.footnote).foregroundStyle(.secondary) }
        }
        .listStyle(.plain)
        .environment(\.editMode, $editing)
        .overlay {
            if folder.status != 0 {
                ContentUnavailableView { Label(fsWhy(folder.status), systemImage: "exclamationmark.triangle") } actions: { Button(W.retry) { files.load(dir) } }
            } else if shown.isEmpty { if folder.loading { ProgressView() } else { ContentUnavailableView(W.folderEmpty, systemImage: "folder") } }
        }
        .refreshable { files.load(dir); while folder.loading { try? await Task.sleep(for: .milliseconds(100)) } }
        .navigationTitle(editing.isEditing ? W.selectN("\(picked.count)") : files.places.first { $0.path == dir }.map { FilesPage.title($0) } ?? RemoteFiles.base(dir))
        .navigationBarTitleDisplayMode(.inline)
        .toolbar {
            ToolbarItem(placement: .topBarTrailing) { menu }
            if editing.isEditing {
                ToolbarItemGroup(placement: .bottomBar) {
                    Button(W.download, systemImage: "square.and.arrow.down") { files.download(dir, names); stopEditing() }.disabled(picked.isEmpty)
                    Spacer()
                    Button(W.trash, systemImage: "trash") { trash = names }.disabled(picked.isEmpty)
                    Spacer()
                    Button(W.done) { stopEditing() }
                }
            }
        }
        .task { files.load(dir) }
        .alert(asking.map { if case .folder = $0 { W.newFolder } else { W.rename } } ?? "", isPresented: .init(get: { asking != nil }, set: { if !$0 { asking = nil } }), presenting: asking) { a in
            TextField(W.name, text: $word)
            Button(W.cancel, role: .cancel) {}
            Button(W.ok) {
                let n = word.trimmingCharacters(in: .whitespacesAndNewlines)
                guard !n.isEmpty else { return }
                switch a { case .folder: files.newFolder(dir, n); case .rename(let old): if n != old { files.rename(dir, old, to: n) } }
            }
        }
        .confirmationDialog(W.trashAsk("\(trash.count)"), isPresented: .init(get: { !trash.isEmpty }, set: { if !$0 { trash = [] } }), titleVisibility: .visible) {
            Button(W.trash, role: .destructive) { files.trash(dir, trash); stopEditing() }
        }
        .fileImporter(isPresented: $fromFiles, allowedContentTypes: [.item, .folder], allowsMultipleSelection: true) { if case .success(let u) = $0 { send(u) } }
        .photosPicker(isPresented: $fromPhotos, selection: $media, matching: .any(of: [.images, .videos]), preferredItemEncoding: .current)
        .onChange(of: media) { _, m in if !m.isEmpty { media = []; send(m) } }
    }

    private var names: [String] { folder.entries.filter { picked.contains($0.name) }.map(\.name) }
    private func stopEditing() { withAnimation { editing = .inactive }; picked = [] }

    private var menu: some View {
        Menu {
            Section(W.upload) {
                Button(W.uploadFiles, systemImage: "folder") { fromFiles = true }
                Button(W.uploadPhotos, systemImage: "photo.on.rectangle") { fromPhotos = true }
            }
            Button(W.newFolder, systemImage: "folder.badge.plus") { word = ""; asking = .folder }
            Button(W.select, systemImage: "checkmark.circle") { withAnimation { editing = .active } }
            Toggle(W.hidden, systemImage: "eye", isOn: $hidden)
            Button(W.reload, systemImage: "arrow.clockwise") { files.load(dir) }
        } label: { Image(systemName: "ellipsis.circle") }
        .accessibilityIdentifier("folder-menu")
    }

    @ViewBuilder private func row(_ e: RemoteEntry) -> some View {
        let label = HStack(spacing: 12) {
            Image(systemName: e.folder ? "folder.fill" : Self.icon(e.name)).foregroundStyle(e.folder ? Color.accentColor : .secondary).frame(width: 26)
            VStack(alignment: .leading, spacing: 1) {
                Text(e.name).lineLimit(1).truncationMode(.middle).foregroundStyle(e.usable ? .primary : .secondary)
                let d = [e.folder ? nil : bytes(e.size), e.date?.formatted(date: .abbreviated, time: .shortened)].compactMap { $0 }
                Text(d.joined(separator: " · ")).font(.footnote).foregroundStyle(.secondary).lineLimit(1)
            }
            if e.link { Image(systemName: "arrowshape.turn.up.right").font(.caption).foregroundStyle(.secondary) }
        }
        .contentShape(.rect)
        Group {
            if editing.isEditing || !e.usable { label }
            else if e.folder { NavigationLink(value: RemoteFiles.join(dir, e.name)) { label } }
            else {
                Menu {
                    Button(W.download, systemImage: "square.and.arrow.down") { files.download(dir, [e.name]) }
                    Button(W.rename, systemImage: "pencil") { word = e.name; asking = .rename(e.name) }
                    Button(W.trash, systemImage: "trash", role: .destructive) { trash = [e.name] }
                } label: { label.frame(maxWidth: .infinity, alignment: .leading) }.tint(.primary)
            }
        }
        .tag(e.name)
        .accessibilityIdentifier("entry-\(e.name)")
        .contextMenu {
            if e.usable, !editing.isEditing {
                Button(W.download, systemImage: "square.and.arrow.down") { files.download(dir, [e.name]) }
                Button(W.rename, systemImage: "pencil") { word = e.name; asking = .rename(e.name) }
                Button(W.trash, systemImage: "trash", role: .destructive) { trash = [e.name] }
            }
        }
    }
    private static func icon(_ name: String) -> String {
        guard let t = UTType(filenameExtension: (name as NSString).pathExtension) else { return "doc" }
        return t.conforms(to: .image) ? "photo" : t.conforms(to: .audiovisualContent) ? "film" : t.conforms(to: .archive) ? "doc.zipper" : t.conforms(to: .text) ? "doc.text" : "doc"
    }

    /// From the Files app: read where they are, lent to this app until they are sent (one in a cloud is fetched first).
    private func send(_ urls: [URL]) {
        let held = urls.filter { $0.startAccessingSecurityScopedResource() }
        Task {
            await Task.detached { for u in urls { NSFileCoordinator().coordinate(readingItemAt: u, error: nil) { _ in } } }.value
            files.upload(urls, to: dir, after: held.map { u in { u.stopAccessingSecurityScopedResource() } })
        }
    }
    private func send(_ items: [PhotosPickerItem]) {
        Task {
            var got = [URL]()
            for i in items { if let m = try? await i.loadTransferable(type: PickedMedia.self) { got.append(m.url) } }
            files.upload(got, to: dir, after: got.map { u in { try? FileManager.default.removeItem(at: u.deletingLastPathComponent()) } })
        }
    }
}

struct TransfersSheet: View {
    @ObservedObject var files: RemoteFiles
    @Environment(\.dismiss) private var dismiss
    @State private var look: URL?

    var body: some View {
        NavigationStack {
            List {
                ForEach(files.moving) { row($0) }
                if !files.moving.isEmpty { Text(W.transfersWhere).font(.footnote).foregroundStyle(.secondary).listRowSeparator(.hidden) }
            }
            .listStyle(.plain)
            .overlay { if files.moving.isEmpty { ContentUnavailableView(W.transfersEmpty, systemImage: "arrow.up.arrow.down", description: Text(W.transfersWhere)) } }
            .navigationTitle(W.transfers).navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { if files.moving.contains(where: { !$0.going }) { Button(W.transfersClear) { files.forgetEnded() } } }
                ToolbarItem(placement: .confirmationAction) { Button(W.done) { dismiss() } }
            }
            .quickLookPreview($look)
        }
        .presentationDetents([.medium, .large])
    }

    private func row(_ m: Moving) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Image(systemName: m.out ? "arrow.up" : "arrow.down").foregroundStyle(.secondary)
                Text(m.sources > 1 ? "\(m.name) +\(m.sources - 1)" : m.name).lineLimit(1).truncationMode(.middle)
                Spacer()
                if m.going {
                    let held = Int(m.held) & YR_TP_USER != 0
                    Button(held ? W.resume : W.pause, systemImage: held ? "play.fill" : "pause.fill") { files.pause(m, !held) }
                    Button(W.cancel, systemImage: "xmark") { files.stop(m) }
                } else if let f = m.file {
                    Button(W.show, systemImage: "eye") { look = f }
                    ShareLink(item: f) { Image(systemName: "square.and.arrow.up") }
                }
            }
            .labelStyle(.iconOnly).buttonStyle(.borderless)
            if m.going { ProgressView(value: m.bytesAll > 0 ? min(1, Double(m.bytes) / Double(m.bytesAll)) : 0) }
            Text(detail(m)).font(.footnote).foregroundStyle(m.state == Int32(YR_TK_FAILED) || m.failed > 0 ? .red : .secondary).monospacedDigit()
                .accessibilityIdentifier("transfer-state")
            if m.state == Int32(YR_TK_ASK) {
                HStack {
                    Text(W.tkAsk("\(m.conflicts)")).font(.footnote)
                    Spacer()
                    Button(W.tkOver) { files.answer(m, YR_TA_OVER) }
                    Button(W.tkBoth) { files.answer(m, YR_TA_BOTH) }
                    Button(W.tkSkip) { files.answer(m, YR_TA_SKIP) }
                }
                .buttonStyle(.bordered).controlSize(.small)
            }
        }
        .padding(.vertical, 4)
    }
    private func detail(_ m: Moving) -> String {
        let size = m.bytesAll > 0 ? "\(bytes(m.bytes)) / \(bytes(m.bytesAll))" : bytes(m.bytes)
        switch Int(m.state) {
        case YR_TK_WAITING: return W.tkWaiting
        case YR_TK_PAUSED: return Int(m.held) & YR_TP_LOCKED != 0 ? W.tkLocked : "\(W.tkPaused) · \(size)"
        case YR_TK_LOST: return "\(W.tkLost) · \(size)"
        case YR_TK_DONE: return m.failed > 0 ? W.tkSomeFailed("\(m.failed)") : "\(W.tkDone) · \(size)"
        case YR_TK_STOPPED: return W.tkStopped
        case YR_TK_FAILED: return W.tkFailed(taskWhy(m.why))
        default: return m.rate > 0 ? "\(size) · \(bytes(UInt64(m.rate)))/s" : size
        }
    }
}
