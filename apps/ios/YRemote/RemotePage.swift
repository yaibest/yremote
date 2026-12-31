// One computer: its picture, what works it around it (a phone held upright: a pad and a bar below; else over it), its files or
// its terminals in front, and what is said while there is no picture.
import Network
import RemoteFiles
import RemoteScreen
import SwiftUI
import YRemoteEngine

struct RemotePage: View {
    @ObservedObject var connection: Connection
    let auto: Auto
    let leave: () -> Void

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            if let s = connection.session {
                SessionPage(connection: connection, session: s, auto: auto, leave: end).id(ObjectIdentifier(s))
            } else {
                Notice(connection: connection, session: nil, leave: end)
            }
        }
        .onAppear { UIApplication.shared.isIdleTimerDisabled = true }
        .onDisappear { UIApplication.shared.isIdleTimerDisabled = false }
    }
    private func end() { connection.end(); leave() }
}

/// Not observed by the page over the picture: a transfer's progress would make it, and its open menu, anew many times a second.
@MainActor private final class Tools: ObservableObject {
    let files: RemoteFiles, terminals: RemoteTerminals
    init(_ s: RemoteSession) { files = remoteFiles(s); terminals = RemoteTerminals(s) }
}

private struct SessionPage: View {
    @ObservedObject var connection: Connection
    @ObservedObject var session: RemoteSession
    let auto: Auto
    let leave: () -> Void
    @StateObject private var tools: Tools
    private var files: RemoteFiles { tools.files }
    @State private var tool: Tool
    @State private var left: Date?
    @State private var figures = false
    @State private var panel = false
    @State private var turned = false
    @ObservedObject private var habits = Habits.shared
    @State private var asking = false
    @State private var second = Timer.publish(every: 1, on: .main, in: .common).autoconnect()
    @State private var net = NetWatch()
    @State private var held = UIBackgroundTaskIdentifier.invalid
    @Environment(\.scenePhase) private var phase

    init(connection c: Connection, session s: RemoteSession, auto: Auto, leave: @escaping () -> Void) {
        connection = c
        session = s
        self.auto = auto
        self.leave = leave
        _tools = StateObject(wrappedValue: Tools(s))
        _tool = State(initialValue: c.tool)
    }

    /// Taller than wide by so much: the picture above, what works it below. By the room there is, not by the device: windows
    /// come in every size.
    private static let upright: CGFloat = 1.2
    private static let bar: CGFloat = 54
    private var words: BoardWords {
        let mac = Int(session.hostOS) <= YR_OS_MAC
        return BoardWords(pages: [W.boardTyping, W.boardShortcuts, W.boardKeys], hide: W.boardHide,
                   shortcuts: [W.scCopy, W.scPaste, W.scCut, W.scUndo, W.scRedo, W.scAll, W.scSave, W.scFind, W.scSwitch, W.scWindows, W.scDesktop, W.scTabNew, W.scClose, W.scQuit,
                               W.scFull, W.scReload, W.scShot, mac ? W.scTasksMac : W.scTasks, mac ? W.scStartMac : W.scStart, W.scInput])     // (by YR_SC_*)
    }

    var body: some View {
        GeometryReader { g in
            let safe = g.safeAreaInsets, w = g.size.width + safe.leading + safe.trailing, h = g.size.height + safe.top + safe.bottom
            let tall = h > w * Self.upright
            let zone = min(max(h * 0.46, 320), 460, h * 0.56)     // (as high as a keyboard: that takes its place and the picture stays)
            let pad = tall && !session.direct && session.acts
            let board = session.keyboard && session.board != BoardPage.typing && session.acts && tool == .picture
            let glass = h < 500                                   // (a phone on its side: the keys over the picture, seen through)
            let keys = tall ? zone : glass ? min(h * 0.62, 260) : min(h * 0.45, 380) + safe.bottom
            let low = board ? (glass && !tall ? 0 : keys) : !tall ? 0 : pad ? zone : Self.bar + safe.bottom
            ZStack(alignment: .topTrailing) {
                if session.picture {
                    RemoteScreen(session, words: words, low: low, fill: tall && session.acts && (pad || w < 600), split: tall && !session.direct, front: tool == .picture && session.seen && session.state == .live)
                        .ignoresSafeArea(.all, edges: tall ? .bottom : .vertical).accessibilityHidden(tool != .picture)     // (the keyboard's too: the view says itself what it covers)
                }
                if tool == .picture, session.seen {
                    if tall { below(pad: pad, room: zone - Self.bar - safe.bottom, board: board) } else { over }
                    if board {
                        Board(session, words: words, glass: glass && !tall).frame(height: keys - safe.bottom).background(Color(white: 0.09).opacity(glass && !tall ? 0 : 1).ignoresSafeArea(edges: [.bottom, .horizontal]))
                            .frame(maxHeight: .infinity, alignment: .bottom)
                    }
                }
                switch tool {
                case .files: FilesPage(files: files, session: session, name: connection.name) { back() }
                case .terminal: TerminalPage(terms: tools.terminals, session: session, name: connection.name) { back() }
                case .picture: EmptyView()
                }
                if session.state != .live || (tool == .picture && !session.seen) { Notice(connection: connection, session: session, leave: leave) }
            }
            .animation(.snappy(duration: 0.2), value: panel)
            .statusBarHidden(tool == .picture && !tall)
            .persistentSystemOverlays(tool == .picture && !tall ? .hidden : .automatic)
            .defersSystemGestures(on: tool == .picture && !tall ? .all : [])
        }
        .ignoresSafeArea(.keyboard, edges: tool == .picture ? .all : [])
        .preferredColorScheme(tool == .picture ? .dark : nil)
        .onReceive(second) { _ in
            if figures || auto.on { session.measure() }
            auto.second(session)
        }
        .onAppear {
            habits.give(session)
            if connection.look { session.lookOnly = true }
            net.start { session.networkChanged() }
            auto.start(session)
            if auto.on { figures = true }
        }
        .onDisappear { net.stop(); release(); if turned { Turn.to(.portrait) } }
        .onChange(of: habits.values) { _, _ in habits.give(session) }
        .onChange(of: session.board) { _, b in if habits.board != b { habits.board = b } }
        .onChange(of: session.seen) { _, s in if s, !session.direct { habits.padSeen += 1 } }
        .onChange(of: session.hostName) { _, _ in connection.live() }
        .onChange(of: session.state) { _, s in if s == .live { connection.live() } }
        .onChange(of: phase) { _, p in
            if p == .background {
                left = Date()
                session.away()
                // (iOS lets it run half a minute more when it says why: files go on that long, the rest when it is back)
                if files.busy { held = UIApplication.shared.beginBackgroundTask { release() } }
            } else if p == .active, let l = left {
                left = nil
                release()
                session.back(after: Date().timeIntervalSince(l))
            }
        }
        .confirmationDialog(W.tasksGoing, isPresented: $asking, titleVisibility: .visible) {
            Button(W.disconnect, role: .destructive, action: leave)
        } message: { Text(W.tasksGoingD) }
    }

    private func release() {
        if held != .invalid { UIApplication.shared.endBackgroundTask(held); held = .invalid }
    }
    private func show(_ t: Tool) {
        session.keyboard = false
        panel = false
        tool = t
        session.cover(t != .picture)
    }
    /// A tool's Done: to the picture, or away when it was opened by itself.
    private func back() { if session.picture { show(.picture) } else { end() } }
    private func end() { if files.busy { asking = true } else { leave() } }

    private func deeds(tall: Bool) -> Deeds {
        Deeds(name: connection.name, tall: tall, turns: UIDevice.current.userInterfaceIdiom == .phone, figures: $figures,
              turn: { panel = false; turned = true; Turn.to(tall ? .landscapeRight : .portrait) }, tool: show, end: end, close: { panel = false })
    }

    /// Held upright: the pad (or the panel in its place) and the bar, where the thumbs are.
    private func below(pad: Bool, room: CGFloat, board: Bool) -> some View {
        VStack(spacing: 0) {
            HStack { Spacer(minLength: 0); if figures { Figures(meter: session.meter) } }.padding(2)
            Spacer(minLength: 0).allowsHitTesting(false)
            if board {
                EmptyView()
            } else if panel {
                Panel(session: session, deeds: deeds(tall: true)).frame(maxWidth: 560).frame(height: room - 8).padding(.horizontal, 8).padding(.top, 8).transition(.move(edge: .bottom).combined(with: .opacity))
            } else if pad {
                TouchPad(session, hints: habits.padSeen <= 3 ? [W.padHint, W.padHintTwo, W.padHintPicture] : [], names: habits.keysTall ? [W.mouseLeft, W.mouseMiddle, W.mouseRight] : nil).frame(height: room)
            }
            if !board { BottomBar(session: session, panel: $panel).frame(height: Self.bar) }
        }
    }

    /// A wide one: over the picture, as little as can be.
    private var over: some View {
        ZStack(alignment: .topTrailing) {
            if panel {
                Color.clear.contentShape(.rect).onTapGesture { panel = false }.ignoresSafeArea().accessibilityHidden(true)
                Panel(session: session, deeds: deeds(tall: false)).frame(width: 340).padding(8).transition(.move(edge: .trailing).combined(with: .opacity))
            } else {
                HStack(alignment: .top, spacing: 8) {
                    if figures { Figures(meter: session.meter) }
                    Button { panel = true } label: {
                        Image(systemName: "ellipsis").font(.headline).frame(width: 40, height: 32).foregroundStyle(.white).background(.black.opacity(0.45), in: .capsule)
                            .frame(width: 52, height: 44).contentShape(.rect)     // (the whole of it is the button: what misses it is a finger on the screen)
                    }
                    .buttonStyle(.plain).accessibilityLabel(W.menu).accessibilityIdentifier("menu")
                }
                .padding(2)
            }
            if habits.keysWide, !session.direct, session.acts, !session.keyboard {
                MouseKeys(session, names: [W.mouseLeft, W.mouseMiddle, W.mouseRight]).frame(width: 220, height: 50).padding(10)
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottomLeading)
            }
        }
    }
}

/// While there is no picture: what is waited for, or why it ended and what can be done.
private struct Notice: View {
    @ObservedObject var connection: Connection
    let session: RemoteSession?
    let leave: () -> Void
    @State private var password = ""
    @State private var remember = false
    @State private var late = false

    private var state: RemoteState { session?.state ?? .closed }
    private var over: Bool { state == .refused || state == .closed }
    private var why: String { session?.why ?? connection.error }

    var body: some View {
        VStack(spacing: 14) {
            if !over { ProgressView().tint(.white) }
            Text(title).font(.headline).multilineTextAlignment(.center)
            if let d = detail { Text(d).font(.footnote).foregroundStyle(.white.opacity(0.75)).multilineTextAlignment(.center) }
            if over, why == "password" {
                SecureField(W.password, text: $password).textContentType(.oneTimeCode).textFieldStyle(.roundedBorder).environment(\.colorScheme, .dark).onSubmit { go() }.accessibilityIdentifier("ask-password")
                Toggle(W.remember, isOn: $remember).font(.footnote)
            }
            HStack(spacing: 12) {
                Button(W.back, action: leave).accessibilityIdentifier("back")
                if over { Button(why == "password" ? W.connect : W.again) { go() }.disabled(why == "password" && password.isEmpty).accessibilityIdentifier("again") }
            }
            .buttonStyle(.bordered).tint(.white)
        }
        .foregroundStyle(.white).padding(24).frame(maxWidth: 360)
        .background(Color(white: 0.12).opacity(0.94), in: .rect(cornerRadius: 18))
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .task(id: state.rawValue) { late = false; try? await Task.sleep(for: .seconds(12)); late = !Task.isCancelled }
    }
    private func go() {
        guard why == "password" else { connection.start(); return }
        let p = password
        password = ""     // (as in ConnectSheet)
        DispatchQueue.main.async { connection.start(password: p, remember: remember) }
    }

    private var title: String {
        let n = connection.name
        return switch state {
        case .connecting, .live: connection.wasLive ? W.reconnecting(n) : W.connecting(n)
        case .asking: W.asking(n)
        case .refused: why == "refused" ? W.refused(n) : W.failed(n)
        case .closed: connection.wasLive ? W.ended(n) : W.failed(n)
        }
    }
    private var detail: String? {
        if over { return why.isEmpty ? nil : whyText(why) }
        if state == .asking { return W.askingD }
        return late ? W.late : nil
    }
}

/// A refusal's reason as the host gave it, in words; the engine's own as it is.
func whyText(_ why: String) -> String {
    if why.hasPrefix("capture: ") { return W.whyCapture(String(why.dropFirst(9))) }
    return switch why {
    case "password": W.whyPassword
    case "refused": W.whyRefused
    case "screen": W.whyScreen
    case "locked": W.whyLocked
    case "update": W.whyUpdate
    case "impostor": W.whyImpostor
    case "codec": W.whyCodec
    case "encoder": W.whyEncoder
    case "hello": W.whyHello
    case "the host ended it": W.whyEnded
    case "bad messages": W.whyBad
    default: why
    }
}

struct Figures: View {
    @ObservedObject var meter: RemoteMeter
    var body: some View {
        let f = meter.figures
        return Text(verbatim: "\(f.width)×\(f.height)  \(Int(f.fps.rounded())) fps  \(Int(f.kbps)) kbit/s\nRTT \(f.rtt)  dec \(ms(f.decode))  show \(ms(f.show))  input \(ms(f.input)) ms")
            .font(.system(size: 11, design: .monospaced)).foregroundStyle(.white).padding(6).background(.black.opacity(0.55), in: .rect(cornerRadius: 6))
            .allowsHitTesting(false)
    }
    private func ms(_ v: Double) -> String { String(format: "%.1f", v) }
}

/// The way out of the phone is another one: Wi-Fi to cellular, a VPN up or down.
final class NetWatch {
    private var monitor: NWPathMonitor?
    private var last: String?
    func start(_ changed: @escaping @MainActor () -> Void) {
        let m = NWPathMonitor()
        m.pathUpdateHandler = { [weak self] p in
            let now = p.availableInterfaces.first?.name ?? ""
            DispatchQueue.main.async {
                guard let self, p.status == .satisfied else { return }
                if let l = self.last, l != now { MainActor.assumeIsolated { changed() } }
                self.last = now
            }
        }
        m.start(queue: .global())
        monitor = m
    }
    func stop() { monitor?.cancel(); monitor = nil }
}
