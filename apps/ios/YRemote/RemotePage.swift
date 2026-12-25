// One computer: its picture with a menu over it, its files or its terminals in front, and what is said while there is none.
import Network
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
        .statusBarHidden(connection.tool == .picture)
        .onAppear { UIApplication.shared.isIdleTimerDisabled = true }
        .onDisappear { UIApplication.shared.isIdleTimerDisabled = false }
    }
    private func end() { connection.end(); leave() }
}

/// Not observed by the page over the picture: a transfer's progress would make it, and its open menu, anew many times a second.
@MainActor private final class Tools: ObservableObject {
    let files: RemoteFiles, terminals: RemoteTerminals
    init(_ s: RemoteSession) { files = RemoteFiles(s); terminals = RemoteTerminals(s) }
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

    var body: some View {
        ZStack(alignment: .topTrailing) {
            if session.picture {
                RemoteScreen(session).ignoresSafeArea(.container, edges: .vertical).ignoresSafeArea(.keyboard).accessibilityHidden(tool != .picture)
            }
            if tool == .picture {
                HStack(alignment: .top, spacing: 8) {
                    if figures { Figures(meter: session.meter) }
                    menu
                }
                .padding(2)
            }
            switch tool {
            case .files: FilesPage(files: files, session: session, name: connection.name) { back() }
            case .terminal: TerminalPage(terms: tools.terminals, session: session, name: connection.name) { back() }
            case .picture: EmptyView()
            }
            if session.state != .live || (tool == .picture && !session.seen) { Notice(connection: connection, session: session, leave: leave) }
        }
        .persistentSystemOverlays(tool == .picture ? .hidden : .automatic)
        .defersSystemGestures(on: tool == .picture ? .all : [])
        .onReceive(second) { _ in
            if figures || auto.on { session.measure() }
            auto.second(session)
        }
        .onAppear { net.start { session.networkChanged() }; auto.start(session); if auto.on { figures = true } }
        .onDisappear { net.stop(); release() }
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
        tool = t
        session.cover(t != .picture)
    }
    /// A tool's Done: to the picture, or away when it was opened by itself.
    private func back() { if session.picture { show(.picture) } else { end() } }
    private func end() { if files.busy { asking = true } else { leave() } }

    private var menu: some View {
        Menu {
            Button(W.keyboard, systemImage: "keyboard") { session.keyboard.toggle() }
            Button(session.direct ? W.touchPad : W.touchDirect, systemImage: session.direct ? "rectangle.and.hand.point.up.left" : "hand.tap") { session.direct.toggle() }
            Button(W.whole, systemImage: "arrow.down.right.and.arrow.up.left") { session.zoom(1) }
            Button(W.sendClip, systemImage: "doc.on.clipboard") { session.paste() }
            if session.sas { Button(W.sas, systemImage: "command.square") { session.sendSAS() } }
            Divider()
            Button(W.openFiles, systemImage: "folder") { show(.files) }
            Button(W.openTerm, systemImage: "terminal") { show(.terminal) }
            Divider()
            if session.displays > 1 {
                ForEach(0..<session.displays, id: \.self) { i in
                    Button(W.displayN("\(i + 1)"), systemImage: i == session.display ? "checkmark" : "display") { session.show(display: i) }
                }
            }
            Picker(W.quality, systemImage: "slider.horizontal.3", selection: $session.quality) {
                Text(W.qSmooth).tag(Int32(YR_Q_SMOOTH))
                Text(W.qSharp).tag(Int32(YR_Q_SHARP))
                Text(W.qOriginal).tag(Int32(YR_Q_ORIGINAL))
            }
            .pickerStyle(.menu)
            Toggle(W.mute, systemImage: "speaker.slash", isOn: $session.muted)
            Button(W.figures, systemImage: "chart.xyaxis.line") { figures.toggle() }
            if session.state == .live, session.seen, !session.canControl { Text(W.viewOnly) }
            Button(W.disconnect, systemImage: "xmark", role: .destructive) { end() }
        } label: {
            Image(systemName: "ellipsis").font(.headline).frame(width: 40, height: 32).foregroundStyle(.white).background(.black.opacity(0.45), in: .capsule)
                .frame(width: 52, height: 44).contentShape(.rect)     // (the whole of it is the button: what misses it is a finger on the screen)
        }
        .accessibilityLabel(W.menu).accessibilityIdentifier("menu")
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
        return late ? W.long : nil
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
