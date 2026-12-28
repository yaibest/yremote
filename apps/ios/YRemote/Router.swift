// What is shown, and what a tap, a scan or a link leads to: one decision for every way in (docs/design/mobile.md).
import AVFAudio
import RemoteScreen
import SwiftUI
import YRemoteEngine

enum Tool: Hashable { case picture, files, terminal }

/// One computer being gone to, and what was typed for it: kept until it ends, so that it can be tried again.
@MainActor final class Connection: ObservableObject, Identifiable {
    let target: String, tool: Tool, look: Bool       // (look: only watched, from the beginning)
    @Published private(set) var session: RemoteSession?
    @Published private(set) var error = ""
    @Published private(set) var wasLive = false
    var name: String
    private var secret: String, password: String, rememberKey: Bool, rememberPassword: Bool
    private let book: Book, sound: Bool

    init(_ book: Book, target: String, name: String, secret: String = "", password: String = "", rememberKey: Bool = false, rememberPassword: Bool = false,
         tool: Tool = .picture, look: Bool = false, sound: Bool = true) {
        self.book = book
        self.target = target
        self.name = name
        self.tool = tool
        self.look = look
        self.sound = sound
        self.secret = secret.isEmpty && !yr_target_number(target) ? Secrets.get(.key, target) : secret
        self.password = password.isEmpty ? Secrets.get(.password, target) : password
        self.rememberKey = rememberKey
        self.rememberPassword = rememberPassword
        start()
    }

    func start() {
        session?.close()
        error = ""
        if sound {
            try? AVAudioSession.sharedInstance().setCategory(.playback, options: .mixWithOthers)
            try? AVAudioSession.sharedInstance().setActive(true)
        }
        do { session = try book.connect(target, secret: secret, password: password, toolsOnly: tool != .picture, sound: sound) }
        catch let e { session = nil; error = e.localizedDescription }
    }
    func start(password: String, remember: Bool) {
        self.password = password
        rememberPassword = remember
        start()
    }

    /// The first time it is live: what was typed was right.
    func live() {
        guard !wasLive, let s = session, !s.hostName.isEmpty else { return }
        wasLive = true
        name = book.computer(target).map { $0.name == $0.sub ? s.hostName : $0.name } ?? s.hostName
        if rememberKey { Secrets.put(.key, target, secret) }
        if rememberPassword { Secrets.put(.password, target, password) }
        if yr_target_number(target) { secret = "" }        // (a code works once; the keys are pinned now)
        book.reached(target, name: s.hostName, os: s.hostOS, path: s.path)
    }
    func end() { session?.close(); session = nil }
}

@MainActor final class Router: ObservableObject {
    enum Sheet: Identifiable {
        case new(target: String, tool: Tool, look: Bool = false), scan, settings
        var id: Int { switch self { case .new: 0; case .scan: 1; case .settings: 2 } }
    }
    @Published var sheet: Sheet?
    @Published var connection: Connection?
    @Published var offline: Computer?                 // asked: try anyway?
    @Published var platformAsk: Invite?               // asked: use its platform?
    @Published var linkAsk: Invite?                   // asked: a link wants a connection
    @Published var say = ""                           // a line to be read, with OK
    @Published private(set) var waiting: Invite?      // its platform's config is coming
    private var offlineTool = Tool.picture, offlineLook = false

    let book: Book
    init(_ b: Book) { book = b }

    func open(_ c: Computer, _ tool: Tool = .picture, look: Bool = false, anyway: Bool = false) {
        if c.online == YR_ON_NO, !anyway {
            book.refresh()
            offlineTool = tool
            offlineLook = look
            offline = c
            return
        }
        if c.isNumber, book.platform.id.isEmpty { say = W.platformNeed; sheet = .settings; return }
        // (a key only when it is remembered; the first time a code, afterwards none)
        if c.isNumber ? !c.paired : Secrets.get(.key, c.target).isEmpty { sheet = .new(target: c.target, tool: tool, look: look); return }
        go(Connection(book, target: c.target, name: c.name, tool: tool, look: look))
    }
    func openAnyway() { if let c = offline { offline = nil; open(c, offlineTool, look: offlineLook, anyway: true) } }

    /// Scanned by the person, or a link they were asked about.
    func open(_ v: Invite) {
        if !v.platform.isEmpty, v.platform != book.platform.id {
            if v.address.isEmpty { say = W.platformUnknown } else { platformAsk = v }
            return
        }
        if book.platform.id.isEmpty { say = W.platformNeed; sheet = .settings; return }
        let t = String(v.number)
        go(Connection(book, target: t, name: book.computer(t)?.name ?? numberText(v.number), secret: v.code))
    }
    func usePlatform(_ v: Invite) {
        waiting = v
        book.usePlatform(v.address, id: v.platform)
    }
    /// The book's platform changed or its fetch ended.
    func platformNews(_ p: Platform) {
        guard let v = waiting, !p.busy else { return }
        waiting = nil
        if p.id == v.platform { open(v) } else { say = platformWhy(p) }
    }

    func url(_ u: URL) {
        guard let v = Invite(u.absoluteString) else { return }
        if connection == nil { sheet = nil; linkAsk = v }
    }

    func go(_ c: Connection) { sheet = nil; connection = c }
}

func platformWhy(_ p: Platform) -> String {
    switch Int(p.why) {
    case 0: ""
    case YR_PFE_ADDRESS: W.pfAddress
    case YR_PFE_NO_MODEL: W.pfModel
    case YR_BPE_ID: W.pfId
    case YR_PFE_NET, YR_PFE_HTTP: W.pfNet(p.text)
    default: W.pfOther
    }
}
