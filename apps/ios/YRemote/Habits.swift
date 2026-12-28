// How this person likes to work, kept on this device and given to every session.
import RemoteScreen
import SwiftUI
import YRemoteEngine

@MainActor final class Habits: ObservableObject {
    static let shared = Habits()
    @AppStorage("touch-direct") var direct = UIDevice.current.userInterfaceIdiom == .pad
    @AppStorage("pointer-speed") var speed = 1.0
    @AppStorage("mouse-keys-tall") var keysTall = true
    @AppStorage("mouse-keys-wide") var keysWide = false
    @AppStorage("key-map") var keymap = Int(YR_KM_AUTO)
    @AppStorage("typing") var typing = false
    @AppStorage("board") var board = BoardPage.typing     // the keyboard's page
    @AppStorage("pad-seen-2") var padSeen = 0              // sessions with the pad: its hints go after the first ones

    struct Values: Equatable { var direct: Bool, speed: Double, keymap: Int, typing: Bool }
    var values: Values { Values(direct: direct, speed: speed, keymap: keymap, typing: typing) }
    func give(_ s: RemoteSession) {
        if s.direct != direct { s.direct = direct }
        s.speed = Float(speed)
        s.keymap = Int32(keymap)
        if s.typing != typing { s.typing = typing }
        if s.board != board { s.board = board }
    }
}
