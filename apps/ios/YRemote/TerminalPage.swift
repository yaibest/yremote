// Terminals on the other computer (libyremote viewer/termc.h): SwiftTerm parses and draws, the engine carries the bytes and
// brings the same shell back after a broken connection. Above the keyboard the same bar as over the picture.
import RemoteScreen
import SwiftTerm
import SwiftUI
import UIKit
import YRemoteEngine

@MainActor final class RemoteTerminals: ObservableObject {
    @Published private(set) var all = [Term]()
    @Published var shown: Int?                       // a Term's place in the count
    @Published private(set) var locked = false
    @Published fileprivate(set) var paste: (term: Term, text: String)?
    let session: RemoteSession
    private var count = 0
    static let most = Int(YR_TERMS_MAX)

    init(_ s: RemoteSession) {
        session = s
        s.onTerminal = { [weak self] e in self?.event(e) }
    }
    var term: Term? { all.first { $0.n == shown } }

    func open() {
        guard all.count < Self.most else { return }
        count += 1
        let t = Term(count, self)
        all.append(t)
        shown = t.n
    }
    func close(_ t: Term) {
        if let v = session.viewer, t.id != 0 { yr_viewer_term_close(v, t.id) }
        all.removeAll { $0 === t }
        if shown == t.n { shown = all.last?.n }
    }
    func pasteNow() { if let p = paste { paste = nil; p.term.view.really(p.text) } }
    func pasteNot() { paste = nil }

    private func event(_ e: yr_term_ev) {
        switch Int(e.kind) {
        case YR_TV_SHELLS: if let s = e.shells, s.pointee.locked != locked { locked = s.pointee.locked }
        case YR_TV_LINK: break
        default:
            guard e.term != 0, let t = all.first(where: { $0.id == e.term }) else { return }
            switch Int(e.kind) {
            case YR_TV_OPENED: if e.lost { t.view.clean() }      // (what comes is its last bytes: from an empty screen)
            case YR_TV_BYTES:
                if let d = e.data { t.view.feed(byteArray: ArraySlice(UnsafeRawBufferPointer(start: d, count: e.len).bindMemory(to: UInt8.self))) }
                if let v = session.viewer { yr_viewer_term_ack(v, e.term, e.len) }
            case YR_TV_EXIT: t.id = 0; t.over = W.termEnded("\(e.status)")
            case YR_TV_FAILED: t.id = 0; t.over = Self.why(e.why)
            default: break
            }
        }
    }
    private static func why(_ w: UInt8) -> String {
        switch Int(w) {
        case YR_TS_MANY: W.termMany
        case YR_TS_GONE: W.termGone
        case YR_TS_LOCKED: W.termLocked
        case YR_TC_DENIED: W.termNotGranted
        case YR_TC_BUSY: W.fsBusy
        case YR_TC_UNAVAILABLE: W.fsUnavailable
        default: W.termNoStart
        }
    }
}

/// One terminal: its view lives as long as it does, shown or not, so nothing it prints is missed.
@MainActor final class Term: NSObject, ObservableObject, TerminalViewDelegate {
    let n: Int
    let view: ShellView
    @Published var title = ""
    @Published var over: String?
    var id: UInt32 = 0
    private weak var owner: RemoteTerminals?
    private let bar = KeyBar()
    private var asked = false

    init(_ n: Int, _ o: RemoteTerminals) {
        self.n = n
        owner = o
        view = ShellView(frame: CGRect(x: 0, y: 0, width: 320, height: 400))
        super.init()
        view.terminalDelegate = self
        view.clean()
        view.nativeBackgroundColor = UIColor(white: 0.05, alpha: 1)
        view.nativeForegroundColor = UIColor(white: 0.86, alpha: 1)
        view.keyboardAppearance = .dark
        bar.overrideUserInterfaceStyle = .dark
        view.inputAccessoryView = bar
        view.many = { [weak self] t in if let self { self.owner?.paste = (self, t) } }
        bar.hide = { [weak self] in _ = self?.view.resignFirstResponder() }
        bar.tap = { [weak self] k in
            guard let self else { return }
            if k.usage >= 0xe0 { self.bar.mods ^= 1 << UInt32(k.usage - 0xe0); return }
            var b = [CChar](repeating: 0, count: Int(YR_TERM_KEY_MAX))
            let c = yr_term_key(k.usage, self.bar.mods, self.view.terminalInputStateSnapshot()?.applicationCursor ?? false, &b)
            self.bar.mods = 0
            self.type(b[..<c].map { UInt8(bitPattern: $0) })
        }
    }
    func again() {
        over = nil
        view.clean()
        begin()
    }
    private func begin() {
        guard let v = owner?.session.viewer else { return }
        let d = view.terminalDimensions
        id = yr_viewer_term_open(v, Int32(d.cols), Int32(d.rows), 0)
        if id == 0 { over = W.termMany }
    }
    private func type(_ b: [UInt8]) {
        guard id != 0, !b.isEmpty, let v = owner?.session.viewer else { return }
        b.withUnsafeBytes { _ = yr_viewer_term_type(v, id, $0.bindMemory(to: CChar.self).baseAddress, b.count) }
    }
    /// Its place on the screen is known: the shell starts at that size.
    fileprivate func laid() { if !asked { asked = true; begin() } }

    nonisolated func send(source: TerminalView, data: ArraySlice<UInt8>) {
        let d = Array(data)
        MainActor.assumeIsolated {
            guard bar.mods != 0, d.first != 0x1b else { type(d); return }     // (Esc first: the terminal's own answer)
            var o = [CChar](repeating: 0, count: d.count + 1)
            let c = d.withUnsafeBytes { yr_term_text($0.bindMemory(to: CChar.self).baseAddress, d.count, bar.mods, &o, o.count) }
            bar.mods = 0
            type(o[..<c].map { UInt8(bitPattern: $0) })
        }
    }
    nonisolated func sizeChanged(source: TerminalView, newCols: Int, newRows: Int) {
        MainActor.assumeIsolated { if id != 0, let v = owner?.session.viewer { yr_viewer_term_size(v, id, Int32(newCols), Int32(newRows)) } }
    }
    nonisolated func setTerminalTitle(source: TerminalView, title t: String) { MainActor.assumeIsolated { title = t } }
    nonisolated func hostCurrentDirectoryUpdate(source: TerminalView, directory: String?) {}
    nonisolated func scrolled(source: TerminalView, position: Double) {}
    nonisolated func requestOpenLink(source: TerminalView, link: String, params: [String: String]) {
        MainActor.assumeIsolated { if let u = URL(string: link), ["http", "https"].contains(u.scheme?.lowercased()) { UIApplication.shared.open(u) } }
    }
    nonisolated func bell(source: TerminalView) {}
    nonisolated func clipboardCopy(source: TerminalView, content: Data) {}     // (a program there does not write this phone's clipboard)
    nonisolated func iTermContent(source: TerminalView, content: ArraySlice<UInt8>) {}
    nonisolated func rangeChanged(source: TerminalView, startY: Int, endY: Int) {}
}

/// More lines than one run as they are pasted, in a program that does not know a paste: asked first.
final class ShellView: TerminalView {
    var many: ((String) -> Void)?
    override func paste(_ sender: Any?) {
        guard let s = UIPasteboard.general.string else { return }
        let lines = s.trimmingCharacters(in: .newlines).split(whereSeparator: \.isNewline).count
        if lines > 1 || s.last?.isNewline == true, terminalInputStateSnapshot()?.bracketedPasteMode != true { many?(s) } else { super.paste(sender) }
    }
    /// An empty screen; the cursor steady (a blinking one keeps the phone drawing) unless a program asks for another.
    func clean() { feed(text: "\u{1b}c\u{1b}[2 q") }
    func really(_ s: String) { send(txt: s.replacingOccurrences(of: "\r\n", with: "\r").replacingOccurrences(of: "\n", with: "\r")) }
}

private struct TermHolder: UIViewRepresentable {
    let term: Term
    func makeUIView(context: Context) -> UIView { Box() }
    func updateUIView(_ b: UIView, context: Context) { (b as? Box)?.hold(term) }
    static func dismantleUIView(_ b: UIView, coordinator: ()) { (b as? Box)?.hold(nil) }

    final class Box: UIView {
        private var term: Term?
        func hold(_ t: Term?) {
            guard t !== term else { return }
            if term?.view.superview === self { term?.view.removeFromSuperview() }
            term = t
            guard let t else { return }
            addSubview(t.view)
            setNeedsLayout()
            DispatchQueue.main.async { if t.over == nil { _ = t.view.becomeFirstResponder() } }
        }
        override func layoutSubviews() {
            super.layoutSubviews()
            guard let term, bounds.width > 40, bounds.height > 40 else { return }
            term.view.frame = bounds
            term.view.layoutIfNeeded()
            term.laid()
        }
    }
}

struct TerminalPage: View {
    @ObservedObject var terms: RemoteTerminals
    @ObservedObject var session: RemoteSession
    let name: String
    let close: () -> Void

    var body: some View {
        NavigationStack {
            Group {
                if session.state == .live, !session.terminals {
                    ContentUnavailableView(W.termNotGranted, systemImage: "terminal", description: Text(W.notGrantedD)).foregroundStyle(.white)
                } else if let t = terms.term {
                    TermHolder(term: t).padding(.horizontal, 4).overlay(alignment: .bottom) { Over(terms: terms, term: t) }
                } else { ProgressView() }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(Color(white: 0.05).ignoresSafeArea())
            .safeAreaInset(edge: .top) { if terms.locked { Text(W.termLocked).font(.footnote).padding(8).frame(maxWidth: .infinity).background(.yellow.opacity(0.25)) } }
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .principal) { switcher }
                ToolbarItem(placement: .topBarTrailing) { Button(W.done, action: close).accessibilityIdentifier("close-tool") }
            }
        }
        .environment(\.colorScheme, .dark)
        .onChange(of: session.terminals, initial: true) { _, on in if on, terms.all.isEmpty { terms.open() } }
        .alert(W.termPasteAsk("\(terms.paste?.text.split(whereSeparator: \.isNewline).count ?? 0)"), isPresented: .init(get: { terms.paste != nil }, set: { if !$0 { terms.pasteNot() } })) {
            Button(W.cancel, role: .cancel) {}
            Button(W.paste) { terms.pasteNow() }
        } message: { Text(W.termPasteD) }
    }

    private var switcher: some View {
        Menu {
            Section { ForEach(terms.all, id: \.n) { t in Button { terms.shown = t.n } label: { if t.n == terms.shown { Label(title(t), systemImage: "checkmark") } else { Text(title(t)) } } } }
            Button(W.termNew, systemImage: "plus") { terms.open() }.disabled(terms.all.count >= RemoteTerminals.most || !session.terminals)
            if let t = terms.term { Button(W.termClose, systemImage: "xmark", role: .destructive) { terms.close(t); if terms.all.isEmpty { close() } } }
        } label: {
            HStack(spacing: 4) {
                VStack(spacing: 0) {
                    if let t = terms.term { Titled(term: t) } else { Text(W.term).font(.headline) }
                    Text(name).font(.caption2).foregroundStyle(.secondary)
                }
                Image(systemName: "chevron.down").font(.caption2.bold())
            }
            .foregroundStyle(.white)
        }
        .accessibilityIdentifier("term-switch")
    }
    private func title(_ t: Term) -> String { t.title.isEmpty ? W.termN("\(t.n)") : t.title }

    private struct Titled: View {
        @ObservedObject var term: Term
        var body: some View { Text(term.title.isEmpty ? W.termN("\(term.n)") : term.title).font(.headline).lineLimit(1) }
    }
    private struct Over: View {
        let terms: RemoteTerminals
        @ObservedObject var term: Term
        var body: some View {
            if let o = term.over {
                VStack(spacing: 10) {
                    Text(o)
                    HStack { Button(W.again) { term.again() }; Button(W.termClose) { terms.close(term) } }.buttonStyle(.bordered)
                }
                .font(.footnote).padding(14).background(.ultraThinMaterial, in: .rect(cornerRadius: 14)).padding()
            }
        }
    }
}
