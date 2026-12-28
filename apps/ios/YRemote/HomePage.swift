// The first page: the saved computers, the recent ones, the account's others (libyremote proto/home.h says which and in
// what order). On a phone one tap goes there and a row's "more" opens its page; where there is room the list is at the left
// and the chosen one's page beside it.
import RemoteScreen
import SwiftUI
import YRemoteEngine

struct HomePage: View {
    @EnvironmentObject private var book: Book
    @EnvironmentObject private var router: Router
    @State private var find = ""
    @State private var renaming: Computer?
    @State private var note = ""
    @State private var chosen: String?          // a target: the one whose page is shown
    @Environment(\.horizontalSizeClass) private var width

    var body: some View {
        Group {
            if width == .regular {
                NavigationSplitView { list(wide: true).modifier(Bar()).navigationSplitViewColumnWidth(min: 300, ideal: 340, max: 420) } detail: {
                    NavigationStack {
                        if let c = chosen.flatMap(book.computer) { ComputerPage(computer: c, rename: rename) } else if !book.computers.isEmpty {
                            ContentUnavailableView(W.pick, systemImage: "display", description: Text(W.pickD))
                        }
                    }
                }
                .navigationSplitViewStyle(.balanced)
                .onAppear { if chosen == nil { chosen = latest } }
                .onChange(of: book.computers.isEmpty) { _, none in if !none, chosen == nil { chosen = latest } }
            } else {
                NavigationStack {
                    list(wide: false).modifier(Bar())
                        .navigationDestination(item: $chosen) { t in if let c = book.computer(t) { ComputerPage(computer: c, rename: rename) } }
                }
            }
        }
        .alert(W.rename, isPresented: .init(get: { renaming != nil }, set: { if !$0 { renaming = nil } }), presenting: renaming) { c in
            TextField(c.sub, text: $note)
            Button(W.cancel, role: .cancel) {}
            Button(W.save) { book.rename(c.target, note.trimmingCharacters(in: .whitespacesAndNewlines)) }
        } message: { _ in Text(W.renameD) }
    }

    private var latest: String? { (book.computers.filter { $0.last != nil }.max { $0.last! < $1.last! } ?? book.computers.first)?.target }
    private func rename(_ c: Computer) { note = c.name == c.sub ? "" : c.name; renaming = c }

    @ViewBuilder private func list(wide: Bool) -> some View {
        let shown = book.computers.filter(matches)
        if book.computers.isEmpty {
            ContentUnavailableView {
                Label(W.homeEmpty, systemImage: "desktopcomputer")
            } description: { Text(W.homeEmptyD) } actions: {
                Button(W.scan) { router.sheet = .scan }.buttonStyle(.borderedProminent)
                Button(W.newConnection) { router.sheet = .new(target: "", tool: .picture) }
                if book.account.number == 0 { Button(W.homeLogin) { router.sheet = .settings } }
            }
        } else {
            List(selection: wide ? $chosen : .constant(nil)) {
                ForEach([(0, W.grpSaved), (1, W.grpRecent), (2, W.grpAccount)], id: \.0) { g, title in
                    let of = shown.filter { $0.group == g }
                    if !of.isEmpty {
                        Section(title) { ForEach(of) { c in if wide { side(c) } else { row(c) } } }
                    }
                }
                if book.more { Text(W.devicesMore).font(.footnote).foregroundStyle(.secondary) }
            }
            .overlay { if shown.isEmpty { ContentUnavailableView(W.noMatch, systemImage: "magnifyingglass") } }
            .searchable(text: $find, prompt: W.search)
            .refreshable { book.refresh(); try? await Task.sleep(for: .seconds(0.8)) }
        }
    }

    private func matches(_ c: Computer) -> Bool {
        let q = find.trimmingCharacters(in: .whitespaces)
        return q.isEmpty || c.name.localizedCaseInsensitiveContains(q) || c.target.contains(q.replacingOccurrences(of: " ", with: ""))
    }

    /// A tap goes there; "more" is its page.
    private func row(_ c: Computer) -> some View {
        HStack(spacing: 4) {
            Button { router.open(c) } label: { face(c) }.buttonStyle(.borderless).tint(.primary).accessibilityIdentifier("computer-\(c.target)")
            Button(W.more, systemImage: "ellipsis") { chosen = c.target }
                .labelStyle(.iconOnly).buttonStyle(.borderless).tint(.secondary).frame(width: 40, height: 44).contentShape(.rect).accessibilityIdentifier("more-\(c.target)")
        }
        .listRowInsets(EdgeInsets(top: 4, leading: 16, bottom: 4, trailing: 6))
        .modifier(Short(computer: c, rename: rename, star: star))
    }
    /// In the list at the left: a tap shows its page beside it.
    private func side(_ c: Computer) -> some View {
        face(c).tag(c.target).accessibilityElement(children: .combine).accessibilityIdentifier("computer-\(c.target)").modifier(Short(computer: c, rename: rename, star: star))
    }
    private func face(_ c: Computer) -> some View {
        HStack(spacing: 12) {
            Image(systemName: c.icon).font(.title3).foregroundStyle(c.online == YR_ON_NO ? Color.secondary : .accentColor).frame(width: 34)
            VStack(alignment: .leading, spacing: 2) {
                Text(c.name).foregroundStyle(c.online == YR_ON_NO ? .secondary : .primary).lineLimit(1)
                Text(detail(c)).font(.footnote).foregroundStyle(.secondary).lineLimit(1)
            }
            Spacer(minLength: 0)
            if c.online != 0 { Online(computer: c) }
        }
        .contentShape(.rect)
    }
    private func detail(_ c: Computer) -> String { [c.sub == c.name ? nil : c.sub, c.lastText].compactMap { $0 }.joined(separator: " · ") }
    private func star(_ c: Computer) { if !book.save(c, !c.saved) { router.say = W.cardsFull } }
}

private struct Bar: ViewModifier {
    @EnvironmentObject private var router: Router
    func body(content: Content) -> some View {
        content.navigationTitle("YRemote").toolbar {
            ToolbarItem(placement: .topBarLeading) {
                Button(W.settings, systemImage: "gearshape") { router.sheet = .settings }.accessibilityIdentifier("settings")
            }
            ToolbarItemGroup(placement: .topBarTrailing) {
                Button(W.scan, systemImage: "qrcode.viewfinder") { router.sheet = .scan }.accessibilityIdentifier("scan")
                Button(W.newConnection, systemImage: "plus") { router.sheet = .new(target: "", tool: .picture) }.accessibilityIdentifier("new")
            }
        }
    }
}

struct Online: View {
    let computer: Computer
    var body: some View {
        HStack(spacing: 5) {
            Circle().fill(computer.online == YR_ON_YES ? Color.green : .secondary).frame(width: 7, height: 7)
            Text(computer.online == YR_ON_YES ? W.stOnline : W.stOffline).font(.footnote).foregroundStyle(.secondary)
        }
    }
}

extension Computer {
    /// By the system it said when it was last reached: which is the Mac and which is not, at a glance.
    var icon: String {
        switch os { case Int(YR_OS_MAC): "desktopcomputer"; case Int(YR_OS_WINDOWS), Int(YR_OS_LINUX): "pc"; default: "display" }
    }
    var system: String? {
        switch os { case Int(YR_OS_MAC): "macOS"; case Int(YR_OS_WINDOWS): "Windows"; case Int(YR_OS_LINUX): "Linux"; default: nil }
    }
    var lastText: String? { last.map { $0.timeIntervalSinceNow > -60 ? W.lastNow : W.lastAt($0.formatted(.relative(presentation: .named))) } }
}

/// A row's short ways: swiped, or held.
private struct Short: ViewModifier {
    @EnvironmentObject private var book: Book
    @EnvironmentObject private var router: Router
    let computer: Computer, rename: (Computer) -> Void, star: (Computer) -> Void
    private var c: Computer { computer }

    func body(content: Content) -> some View {
        content.swipeActions(edge: .leading) {
            Button(c.saved ? W.starRemove : W.starAdd, systemImage: c.saved ? "star.slash" : "star") { star(c) }.tint(.yellow)
        }
        .swipeActions {
            if c.group != 2 { Button(W.forget, systemImage: "trash", role: .destructive) { book.forget(c.target) } }
        }
        .contextMenu {
            Button(W.openFiles, systemImage: "folder") { router.open(c, .files) }
            Button(W.openTerm, systemImage: "terminal") { router.open(c, .terminal) }
            Divider()
            Button(c.saved ? W.starRemove : W.starAdd, systemImage: c.saved ? "star.slash" : "star") { star(c) }
            Button(W.rename, systemImage: "pencil") { rename(c) }
            Button(W.copyTarget, systemImage: "doc.on.doc") { UIPasteboard.general.string = c.target }
            Divider()
            if !Secrets.get(.key, c.target).isEmpty || !Secrets.get(.password, c.target).isEmpty {
                Button(W.forgetCreds, systemImage: "key.slash") { Secrets.forget(c.target) }
            }
            if c.group != 2 { Button(W.forget, systemImage: "trash", role: .destructive) { book.forget(c.target) } }
        }
    }

}
