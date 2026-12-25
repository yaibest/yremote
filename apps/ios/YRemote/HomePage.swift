// The first page: the saved computers, the recent ones, the account's others (libyremote proto/home.h says which and in
// what order); one tap goes there.
import RemoteScreen
import SwiftUI
import YRemoteEngine

struct HomePage: View {
    @EnvironmentObject private var book: Book
    @EnvironmentObject private var router: Router
    @State private var find = ""
    @State private var renaming: Computer?
    @State private var note = ""

    var body: some View {
        NavigationStack {
            list
                .navigationTitle("YRemote")
                .toolbar {
                    ToolbarItem(placement: .topBarLeading) {
                        Button(W.settings, systemImage: "gearshape") { router.sheet = .settings }.accessibilityIdentifier("settings")
                    }
                    ToolbarItemGroup(placement: .topBarTrailing) {
                        Button(W.scan, systemImage: "qrcode.viewfinder") { router.sheet = .scan }.accessibilityIdentifier("scan")
                        Button(W.newConnection, systemImage: "plus") { router.sheet = .new(target: "", tool: .picture) }.accessibilityIdentifier("new")
                    }
                }
        }
        .alert(W.rename, isPresented: .init(get: { renaming != nil }, set: { if !$0 { renaming = nil } }), presenting: renaming) { c in
            TextField(c.sub, text: $note)
            Button(W.cancel, role: .cancel) {}
            Button(W.save) { book.rename(c.target, note.trimmingCharacters(in: .whitespacesAndNewlines)) }
        } message: { _ in Text(W.renameD) }
    }

    @ViewBuilder private var list: some View {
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
            List {
                ForEach([(0, W.grpSaved), (1, W.grpRecent), (2, W.grpAccount)], id: \.0) { g, title in
                    let of = shown.filter { $0.group == g }
                    if !of.isEmpty {
                        Section(title) { ForEach(of) { row($0) } }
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

    private func row(_ c: Computer) -> some View {
        Button { router.open(c) } label: {
            HStack(spacing: 12) {
                Image(systemName: "desktopcomputer").font(.title3).foregroundStyle(c.online == 2 ? Color.secondary : .accentColor).frame(width: 34)
                VStack(alignment: .leading, spacing: 2) {
                    Text(c.name).foregroundStyle(.primary).lineLimit(1)
                    Text(detail(c)).font(.footnote).foregroundStyle(.secondary).lineLimit(1)
                }
                Spacer(minLength: 0)
                if c.online != 0 {
                    HStack(spacing: 5) {
                        Circle().fill(c.online == 1 ? Color.green : .secondary).frame(width: 7, height: 7)
                        Text(c.online == 1 ? W.stOnline : W.stOffline).font(.footnote).foregroundStyle(.secondary)
                    }
                }
            }
            .contentShape(.rect)
        }
        .tint(.primary)
        .accessibilityIdentifier("computer-\(c.target)")
        .swipeActions(edge: .leading) {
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
            Button(W.rename, systemImage: "pencil") { note = c.name == c.sub ? "" : c.name; renaming = c }
            Button(W.copyTarget, systemImage: "doc.on.doc") { UIPasteboard.general.string = c.target }
            Divider()
            if !Secrets.get(.key, c.target).isEmpty || !Secrets.get(.password, c.target).isEmpty {
                Button(W.forgetCreds, systemImage: "key.slash") { Secrets.forget(c.target) }
            }
            if c.group != 2 { Button(W.forget, systemImage: "trash", role: .destructive) { book.forget(c.target) } }
        }
    }

    private func detail(_ c: Computer) -> String {
        let when = c.last.map { $0.timeIntervalSinceNow > -60 ? W.lastNow : W.lastAt($0.formatted(.relative(presentation: .named))) }
        return [c.sub == c.name ? nil : c.sub, when].compactMap { $0 }.joined(separator: " · ")
    }
    private func star(_ c: Computer) { if !book.save(c, !c.saved) { router.say = W.cardsFull } }
}
