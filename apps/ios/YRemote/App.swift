import RemoteFiles
import RemoteScreen
import SwiftUI
import YRemoteEngine

@main struct YRemoteApp: App {
    @StateObject private var book: Book
    @StateObject private var router: Router

    init() {
        #if DEBUG
        Fingers.start()
        #endif
        try? FileManager.default.removeItem(at: RemoteFiles.uploads)     // (copies a run before this one did not get to send)
        // (tests: -fresh 1: a data folder of its own, empty)
        let a = ProcessInfo.processInfo.arguments
        let fresh = a.contains("-fresh") ? FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true) : nil
        let b = Book(dir: fresh)
        _book = StateObject(wrappedValue: b)
        _router = StateObject(wrappedValue: Router(b))
    }
    var body: some Scene {
        WindowGroup { RootView().environmentObject(book).environmentObject(router) }
    }
}

struct RootView: View {
    @EnvironmentObject private var book: Book
    @EnvironmentObject private var router: Router
    @Environment(\.scenePhase) private var phase
    @State private var auto = Auto()

    var body: some View {
        ZStack {
            HomePage().disabled(router.waiting != nil)
            if router.waiting != nil { ProgressView(W.fetching).padding(24).background(.regularMaterial, in: .rect(cornerRadius: 14)) }
        }
        .fullScreenCover(item: $router.connection) { c in RemotePage(connection: c, auto: auto) { router.connection = nil } }
        .sheet(item: $router.sheet) { s in
            Group {
                switch s {
                case .new(let target, let tool, let look): ConnectSheet(tool: tool, look: look, target: target)
                case .scan: ScanPage()
                case .settings: SettingsPage()
                }
            }
            .modifier(Says())            // (an alert is shown by what is in front)
        }
        .modifier(Says(when: router.sheet == nil))
        .modifier(Questions())
        .onChange(of: book.platform) { _, p in router.platformNews(p) }
        .onChange(of: phase) { _, p in if p == .active { book.refresh() } }
        .onOpenURL { router.url($0) }
        .onAppear {
            guard router.connection == nil, let t = auto.target else { return }
            router.go(Connection(book, target: t, name: t, secret: auto.key, password: auto.password, sound: false))
        }
    }
}

private struct Says: ViewModifier {
    @EnvironmentObject private var router: Router
    var when = true
    func body(content: Content) -> some View {
        content.alert(router.say, isPresented: .init(get: { when && !router.say.isEmpty }, set: { if !$0 { router.say = "" } })) { Button(W.ok) {} }
    }
}

private struct Questions: ViewModifier {
    @EnvironmentObject private var book: Book
    @EnvironmentObject private var router: Router

    func body(content: Content) -> some View {
        content
            .alert(router.offline.map { W.offlineTitle($0.name) } ?? "", isPresented: .init(get: { router.offline != nil }, set: { if !$0 { router.offline = nil } }), presenting: router.offline) { c in
                Button(W.cancel, role: .cancel) {}
                Button(W.tryAnyway) { router.offline = c; router.openAnyway() }
            } message: { _ in Text(W.offlineD) }
            .alert(router.platformAsk.map { W.platformAsk($0.address) } ?? "", isPresented: .init(get: { router.platformAsk != nil }, set: { if !$0 { router.platformAsk = nil } }), presenting: router.platformAsk) { v in
                Button(W.cancel, role: .cancel) {}
                Button(W.platformUse) { router.usePlatform(v) }
            } message: { _ in Text(book.platform.id.isEmpty ? W.platformAskD : W.platformAskReplace(book.platform.name)) }
            .alert(router.linkAsk.map { W.linkAsk(numberText($0.number)) } ?? "", isPresented: .init(get: { router.linkAsk != nil }, set: { if !$0 { router.linkAsk = nil } }), presenting: router.linkAsk) { v in
                Button(W.cancel, role: .cancel) {}
                Button(W.connect) { router.open(v) }
            } message: { _ in Text(W.linkAskD) }
    }
}
