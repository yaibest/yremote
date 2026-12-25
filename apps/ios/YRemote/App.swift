import AVFAudio
import Network
import RemoteScreen
import SwiftUI

@main struct YRemoteApp: App {
    var body: some Scene { WindowGroup { RootView() } }
}

struct RootView: View {
    @State private var session: RemoteSession?
    @State private var auto = Auto()

    var body: some View {
        Group {
            if let session { RemotePage(session: session, auto: auto) { self.session = nil } }
            else { ConnectPage { self.session = $0 } }
        }
        .onAppear {
            guard session == nil, let t = auto.target else { return }
            do { session = try RemoteSession(t, sound: false) } catch { print("auto: \(error.localizedDescription)") }
        }
    }
}

struct ConnectPage: View {
    let open: (RemoteSession) -> Void
    @AppStorage("address") private var address = ""
    @State private var key = Keychain.get("key")
    @State private var password = Keychain.get("password")
    @State private var error = ""

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    TextField(Words.address, text: $address, prompt: Text(verbatim: Words.addressHint)).keyboardType(.numbersAndPunctuation).accessibilityIdentifier("address")
                    SecureField(Words.key, text: $key).accessibilityIdentifier("key")
                    SecureField(Words.password, text: $password)
                } header: { Text(Words.direct) } footer: { Text(error.isEmpty ? Words.directNote : error).foregroundStyle(error.isEmpty ? Color.secondary : .red) }
                .textInputAutocapitalization(.never)
                .autocorrectionDisabled()
                Button(Words.connect) { go() }.disabled(address.isEmpty || key.isEmpty).accessibilityIdentifier("connect")
            }
            .navigationTitle("YRemote")
        }
    }

    private func go() {
        let parts = address.trimmingCharacters(in: .whitespaces).split(separator: ":")
        guard parts.count == 2, let port = UInt16(parts[1]), port > 0 else { error = Words.badAddress; return }
        error = ""
        Keychain.put("key", key)
        Keychain.put("password", password)
        try? AVAudioSession.sharedInstance().setCategory(.playback, options: .mixWithOthers)
        try? AVAudioSession.sharedInstance().setActive(true)
        do { open(try RemoteSession(RemoteTarget(host: String(parts[0]), port: port, key: key, password: password))) } catch let e { error = e.localizedDescription }
    }
}

struct RemotePage: View {
    @ObservedObject var session: RemoteSession
    let auto: Auto
    let leave: () -> Void
    @Environment(\.scenePhase) private var phase
    @State private var left: Date?
    @State private var figures = false
    @State private var second = Timer.publish(every: 1, on: .main, in: .common).autoconnect()
    @State private var net = NetWatch()

    var body: some View {
        ZStack(alignment: .topTrailing) {
            Color.black.ignoresSafeArea()
            RemoteScreen(session).ignoresSafeArea(.container, edges: .vertical).ignoresSafeArea(.keyboard)
            if session.state != .live || !session.seen {
                VStack(spacing: 12) {
                    if session.state == .connecting || session.state == .asking || session.state == .live { ProgressView().tint(.white) }
                    Text(Words.states[session.state == .live ? 0 : Int(session.state.rawValue)]).font(.headline)
                    if !session.why.isEmpty { Text(session.why).font(.footnote).opacity(0.7) }
                    Button(Words.leave, action: end).buttonStyle(.bordered).tint(.white)
                }
                .foregroundStyle(.white).padding(24).background(.black.opacity(0.6), in: .rect(cornerRadius: 16))
                .frame(maxWidth: .infinity, maxHeight: .infinity)
            }
            HStack(alignment: .top, spacing: 8) {
                if figures { Figures(meter: session.meter) }
                menu
            }
            .padding(2)
        }
        .statusBarHidden()
        .persistentSystemOverlays(.hidden)
        .defersSystemGestures(on: .all)
        .onReceive(second) { _ in
            if figures || auto.on { session.measure() }
            auto.second(session)
        }
        .onAppear { UIApplication.shared.isIdleTimerDisabled = true; net.start { session.networkChanged() }; auto.start(session); if auto.on { figures = true } }
        .onDisappear { UIApplication.shared.isIdleTimerDisabled = false; net.stop() }
        .onChange(of: phase) { _, p in
            if p == .background { left = Date(); session.away() }
            else if p == .active, let l = left { left = nil; session.back(after: Date().timeIntervalSince(l)) }
        }
    }

    private var menu: some View {
        Menu {
            Button(Words.keyboard, systemImage: "keyboard") { session.keyboard.toggle() }
            Button(session.direct ? Words.pad : Words.touch, systemImage: session.direct ? "rectangle.and.hand.point.up.left" : "hand.tap") { session.direct.toggle() }
            Button(Words.whole, systemImage: "arrow.down.right.and.arrow.up.left") { session.zoom(1) }
            Button(Words.paste, systemImage: "doc.on.clipboard") { session.paste() }
            if session.displays > 1 {
                ForEach(0..<session.displays, id: \.self) { i in
                    Button(Words.display(i), systemImage: i == session.display ? "checkmark" : "display") { session.show(display: i) }
                }
            }
            Button(Words.figures, systemImage: "chart.xyaxis.line") { figures.toggle() }
            Button(Words.leave, systemImage: "xmark", role: .destructive, action: end)
        } label: {
            Image(systemName: "ellipsis").font(.headline).frame(width: 40, height: 32).foregroundStyle(.white).background(.black.opacity(0.45), in: .capsule)
                .frame(width: 52, height: 44).contentShape(.rect)     // (the whole of it is the button: what misses it is a finger on the screen)
        }
        .accessibilityIdentifier("menu")
    }

    private func end() { session.close(); leave() }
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

/// The measuring run (docs/lab.md "手机"): -direct host:port -key K [-seconds 20] [-still 1]: connects by itself, moves the
/// pointer round and round, prints the figures each second and ends. Nothing without these arguments.
final class Auto {
    let target: RemoteTarget?
    private let seconds: Int, still: Bool
    private var at = 0, n = 0, timer: Timer?, turn = 0.0
    var on: Bool { target != nil }

    init() {
        let a = ProcessInfo.processInfo.arguments
        func arg(_ n: String) -> String? { a.firstIndex(of: n).flatMap { $0 + 1 < a.count ? a[$0 + 1] : nil } }
        let p = (arg("-direct") ?? "").split(separator: ":")
        target = p.count == 2 ? RemoteTarget(host: String(p[0]), port: UInt16(p[1]) ?? 0, key: arg("-key") ?? "", password: "") : nil
        seconds = Int(arg("-seconds") ?? "") ?? 20
        still = arg("-still") != nil
    }

    @MainActor func start(_ s: RemoteSession) {
        guard on, !still else { return }
        s.direct = false
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 60, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated {
                guard let self, s.state == .live else { return }
                if self.n % 120 == 0 { s.pretend(2, 0, 0); s.pretend(0, 300, 200) }   // (put down again: after the app was away too)
                self.n += 1
                self.turn += 0.08
                s.pretend(1, Float(300 + 80 * cos(self.turn)), Float(200 + 80 * sin(self.turn)))
            }
        }
    }

    @MainActor func second(_ s: RemoteSession) {
        guard on else { return }
        at += 1
        let f = s.figures
        print(String(format: "auto %d: state %d %dx%d fps %.0f kbps %.0f rtt %d decode %.1f show %.1f input %.1f decoded %llu failed %llu %@", at, s.state.rawValue, f.width, f.height, f.fps, f.kbps, f.rtt, f.decode, f.show, f.input, f.decoded, f.failed, s.why))
        fflush(stdout)
        if at >= seconds { s.close(); print("auto: done"); fflush(stdout); exit(0) }
    }
}
