// What can be done to the computer looked at: in the lower half of a phone held upright (the picture stays in sight above
// it), at the right of a wide screen.
import RemoteScreen
import SwiftUI
import YRemoteEngine

/// What the panel and the bar ask of the page.
@MainActor struct Deeds {
    let name: String
    let tall: Bool
    var turns: Bool                       // a phone: it has two ways to be held
    var figures: Binding<Bool>
    let turn: () -> Void, tool: (Tool) -> Void, end: () -> Void, close: () -> Void
}

struct Panel: View {
    @ObservedObject var session: RemoteSession
    @ObservedObject var habits = Habits.shared
    let deeds: Deeds
    @State private var sent = false

    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 10) {
                Text(deeds.name).font(.subheadline.weight(.semibold)).lineLimit(1)
                Spacer(minLength: 0)
                Button(W.disconnect, systemImage: "xmark.circle.fill", role: .destructive, action: deeds.end)
                    .font(.subheadline.weight(.medium)).buttonStyle(.borderedProminent).buttonBorderShape(.capsule).controlSize(.small).tint(.red)
            }
            .padding(.horizontal, 14).padding(.vertical, 10)
            ScrollView {
                VStack(spacing: 12) {
                    tiles
                    if session.acts { if !deeds.tall || !habits.direct { touch }; keys }
                    picture
                }
                .padding(.horizontal, 12).padding(.bottom, 14)
            }
            .scrollBounceBehavior(.basedOnSize)
        }
        .foregroundStyle(.white)
        .background(Color(white: 0.11), in: .rect(cornerRadius: 18))
        .environment(\.colorScheme, .dark)
        .accessibilityElement(children: .contain).accessibilityIdentifier("panel")
    }

    // MARK: the tiles

    private var tiles: some View {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 72), spacing: 8)], spacing: 8) {
            if session.acts, !deeds.tall {
                tile(W.keyboard, "keyboard", on: session.keyboard) { session.keyboard.toggle(); deeds.close() }
                tile(W.allWindows, "rectangle.3.group") { session.windows(); deeds.close() }
                tile(W.showDesktop, "menubar.dock.rectangle") { session.desktop(); deeds.close() }
            }
            if deeds.turns { tile(W.rotate, "rectangle.landscape.rotate", act: deeds.turn) }
            tile(session.zoomed ? W.whole : W.larger, session.zoomed ? "arrow.down.right.and.arrow.up.left" : "arrow.up.left.and.arrow.down.right") { session.zoom(session.zoomed ? 1 : 2) }
            tile(W.sound, session.muted ? "speaker.slash" : "speaker.wave.2", on: !session.muted) { session.muted.toggle() }
            if session.canControl { tile(W.lookOnly, "eye", on: session.lookOnly) { session.keyboard = false; session.lookOnly.toggle() } }
            if session.acts {
                tile(W.sendClip, sent ? "checkmark" : "doc.on.clipboard") {
                    session.paste()
                    sent = true
                    Task { try? await Task.sleep(for: .seconds(1.2)); sent = false }
                }
                if session.sas { tile(W.sas, "command.square") { session.sendSAS() } }
            }
            tile(W.openFiles, "folder") { deeds.tool(.files) }
            tile(W.openTerm, "terminal") { deeds.tool(.terminal) }
            tile(W.figures, "chart.xyaxis.line", on: deeds.figures.wrappedValue) { deeds.figures.wrappedValue.toggle() }
        }
    }
    private func tile(_ t: String, _ icon: String, on: Bool = false, act: @escaping () -> Void) -> some View {
        Button(action: act) {
            VStack(spacing: 4) {
                Image(systemName: icon).font(.system(size: 18)).frame(height: 24)
                Text(t).font(.system(size: 11)).multilineTextAlignment(.center).lineLimit(2).minimumScaleFactor(0.8)
            }
            .padding(.horizontal, 4).frame(maxWidth: .infinity, minHeight: 64)
            .foregroundStyle(.white).background(on ? Color.accentColor : Color(white: 0.2), in: .rect(cornerRadius: 12)).contentShape(.rect)
        }
        .buttonStyle(.plain).accessibilityAddTraits(on ? .isSelected : [])
    }

    // MARK: the rows

    private func group(@ViewBuilder _ of: () -> some View) -> some View {
        VStack(spacing: 10) { of() }.font(.subheadline).padding(12).background(Color(white: 0.16), in: .rect(cornerRadius: 12))
    }
    private func row(_ t: String, @ViewBuilder _ of: () -> some View) -> some View {
        HStack(spacing: 12) { Text(t); Spacer(minLength: 0); of() }.frame(minHeight: 30)
    }

    private var touch: some View {
        group {
            if !deeds.tall {      // (upright the bar has it: the pad there or put away)
                Picker(W.touch, selection: $habits.direct) {
                    Text(W.touchPad).tag(false)
                    Text(W.touchDirect).tag(true)
                }
                .pickerStyle(.segmented)
            }
            if !habits.direct {
                row(W.speed) {
                    Image(systemName: "tortoise").foregroundStyle(.secondary)
                    Slider(value: $habits.speed, in: Double(YR_TOUCH_SPEED_MIN)...Double(YR_TOUCH_SPEED_MAX)).frame(maxWidth: 170).accessibilityLabel(W.speed)
                    Image(systemName: "hare").foregroundStyle(.secondary)
                }
                Toggle(W.mouseKeys, isOn: deeds.tall ? $habits.keysTall : $habits.keysWide)
            }
        }
    }

    private var keys: some View {
        group {
            row(W.keyMap) {
                Picker(W.keyMap, selection: $habits.keymap) {
                    Text(W.kmAuto).tag(Int(YR_KM_AUTO))
                    Text(W.kmCtrlCmd).tag(Int(YR_KM_CTRL_CMD))
                    Text(W.kmAltCmd).tag(Int(YR_KM_ALT_CMD))
                    Text(W.kmPhysical).tag(Int(YR_KM_PHYSICAL))
                }
                .labelsHidden().pickerStyle(.menu)
            }
            Toggle(isOn: $habits.typing) {
                Text(W.typing)
                Text(W.typingD).font(.caption).foregroundStyle(.secondary)
            }
        }
    }

    private var picture: some View {
        group {
            Picker(W.quality, selection: $session.quality) {
                Text(W.qSmooth).tag(Int32(YR_Q_SMOOTH))
                Text(W.qSharp).tag(Int32(YR_Q_SHARP))
                Text(W.qOriginal).tag(Int32(YR_Q_ORIGINAL))
            }
            .pickerStyle(.segmented)
            if session.displays > 1 {
                row(W.display) {
                    Picker(W.display, selection: .init(get: { session.display }, set: { session.show(display: $0) })) {
                        ForEach(0..<session.displays, id: \.self) { Text(W.displayN("\($0 + 1)")).tag($0) }
                    }
                    .labelsHidden().pickerStyle(.menu)
                }
            }
            if session.modes, session.acts, let z = session.sizes() {
                row(W.resolution) {
                    Menu {
                        size(W.resOwn, z.now == z.own) { session.size(nil) }
                        if let f = z.fit { size(W.resFit(text(f)), z.now == f) { session.size(f) } }
                        Divider()
                        ForEach(z.all, id: \.self) { s in size(text(s), z.now == s) { session.size(s) } }
                    } label: { HStack(spacing: 4) { Text(text(z.now)); Image(systemName: "chevron.up.chevron.down").font(.caption2) } }
                    .accessibilityIdentifier("resolution")
                }
            }
            if session.seen, !session.canControl { Text(W.viewOnly).font(.footnote).foregroundStyle(.secondary) }
        }
    }
    private func text(_ s: RemoteSizes.Size) -> String { "\(s.w) × \(s.h)" }
    @ViewBuilder private func size(_ t: String, _ on: Bool, _ act: @escaping () -> Void) -> some View {
        if on { Button(t, systemImage: "checkmark", action: act) } else { Button(t, action: act) }
    }
}

/// The five at the bottom of a phone held upright.
struct BottomBar: View {
    @ObservedObject var session: RemoteSession
    @ObservedObject var habits = Habits.shared
    @Binding var panel: Bool

    var body: some View {
        HStack(spacing: 0) {
            if session.acts {
                item(W.allWindows, "rectangle.3.group") { session.windows() }
                item(W.showDesktop, "menubar.dock.rectangle") { session.desktop() }
                item(W.touchPad, habits.direct ? "rectangle.and.hand.point.up.left" : "rectangle.and.hand.point.up.left.filled", on: !habits.direct && !panel) {
                    // (the pad, or its room to the picture; from the panel first the pad again)
                    if panel, !habits.direct { panel = false } else { panel = false; habits.direct.toggle() }
                }
                .accessibilityIdentifier("bar-pad")
                item(W.keyboard, "keyboard") { panel = false; session.keyboard = true }
            }
            item(W.menu, panel ? "chevron.down.circle.fill" : "ellipsis.circle", on: panel) { panel.toggle() }.accessibilityIdentifier("menu")
        }
        .frame(maxWidth: 560).frame(maxWidth: .infinity)
    }
    private func item(_ t: String, _ icon: String, on: Bool = false, act: @escaping () -> Void) -> some View {
        Button(action: act) {
            VStack(spacing: 3) {
                Image(systemName: icon).font(.system(size: 19)).frame(height: 24)
                Text(t).font(.system(size: 10.5)).lineLimit(1).minimumScaleFactor(0.8)
            }
            .foregroundStyle(on ? Color.accentColor : .white).frame(maxWidth: .infinity, maxHeight: .infinity).contentShape(.rect)
        }
        .buttonStyle(.plain)
    }
}

/// Turns the phone's picture without the phone (its lock on turning does not matter then).
@MainActor enum Turn {
    static func to(_ m: UIInterfaceOrientationMask) {
        let s = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first { $0.activationState == .foregroundActive }
        s?.requestGeometryUpdate(.iOS(interfaceOrientations: m)) { e in print("turn: \(e.localizedDescription)") }
    }
}
