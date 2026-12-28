// The run that measures by itself; nothing in it without its arguments.
import Foundation
import RemoteScreen

/// The measuring run (docs/lab.md "手机"): -direct host:port -key K [-password P] [-seconds 20] [-still 1]: connects by itself, moves the
/// pointer round and round, prints the figures each second and ends. Nothing without these arguments.
final class Auto {
    let target: String?, key: String, password: String
    private let seconds: Int, still: Bool
    private static let pad: Float = 620      // (on the pad of a phone held upright: on the picture a finger moves that)
    private var at = 0, n = 0, timer: Timer?, turn = 0.0
    var on: Bool { target != nil }

    init() {
        let a = ProcessInfo.processInfo.arguments
        func arg(_ n: String) -> String? { a.firstIndex(of: n).flatMap { $0 + 1 < a.count ? a[$0 + 1] : nil } }
        target = arg("-direct")
        key = arg("-key") ?? ""
        password = arg("-password") ?? ""
        seconds = Int(arg("-seconds") ?? "") ?? 20
        still = arg("-still") != nil
    }

    @MainActor func start(_ s: RemoteSession) {
        guard on, !still else { return }
        s.direct = false
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 60, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated {
                guard let self, s.state == .live else { return }
                if self.n % 120 == 0 { s.pretend(2, 0, 0); s.pretend(0, 200, Self.pad) }   // (put down again: after the app was away too)
                self.n += 1
                self.turn += 0.08
                s.pretend(1, Float(200 + 80 * cos(self.turn)), Self.pad + Float(80 * sin(self.turn)))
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
