// The computer's QR code, by the camera or from a picture (a screenshot somebody sent): both give the link's text, the
// engine reads it (libyremote proto/invite.h).
import AVFoundation
import PhotosUI
import SwiftUI
import Vision

struct ScanPage: View {
    @EnvironmentObject private var router: Router
    @Environment(\.dismiss) private var dismiss
    @Environment(\.openURL) private var openURL
    @State private var access = AVCaptureDevice.authorizationStatus(for: .video)
    @State private var picked: PhotosPickerItem?
    @State private var said = ""

    var body: some View {
        NavigationStack {
            ZStack(alignment: .bottom) {
                if AVCaptureDevice.default(for: .video) == nil { ContentUnavailableView(W.scanNoCamera, systemImage: "video.slash") }
                else if access == .denied || access == .restricted {
                    ContentUnavailableView {
                        Label(W.scanDenied, systemImage: "video.slash")
                    } actions: { Button(W.openSettings) { if let u = URL(string: UIApplication.openSettingsURLString) { openURL(u) } } }
                } else if access == .authorized {
                    Camera { found($0) }.ignoresSafeArea()
                    VStack(spacing: 4) {
                        Text(said.isEmpty ? W.scanHint : said).font(.headline)
                        Text(W.scanWhere).font(.footnote)
                    }
                    .multilineTextAlignment(.center).padding(14).background(.ultraThinMaterial, in: .rect(cornerRadius: 14)).padding(28)
                }
            }
            .navigationTitle(W.scan).navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button(W.cancel) { dismiss() } }
                ToolbarItem(placement: .primaryAction) { PhotosPicker(selection: $picked, matching: .images) { Label(W.scanPhoto, systemImage: "photo") }.accessibilityIdentifier("photo") }
            }
            .task { if access == .notDetermined { access = await AVCaptureDevice.requestAccess(for: .video) ? .authorized : .denied } }
            .onChange(of: picked) { _, p in
                guard let p else { return }
                Task {
                    let codes = await Self.read(try? await p.loadTransferable(type: Data.self))
                    picked = nil
                    if codes.isEmpty { router.say = W.scanNone } else if !codes.contains(where: found) { router.say = W.scanNotOurs }
                }
            }
        }
    }

    private func found(_ text: String) -> Bool {
        guard let v = Invite(text) else { said = W.scanNotOurs; return false }
        router.sheet = nil
        // (what it leads to may be a question: over the first page, once this one is gone)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { router.open(v) }
        return true
    }

    private static func read(_ d: Data?) async -> [String] {
        guard let d else { return [] }
        return await Task.detached {
            let r = VNDetectBarcodesRequest()
            r.symbologies = [.qr]
            try? VNImageRequestHandler(data: d).perform([r])
            return (r.results ?? []).compactMap(\.payloadStringValue)
        }.value
    }
}

/// AVFoundation's metadata output on the back camera, QR codes only; found(text) true: that was it, the camera stops.
private struct Camera: UIViewControllerRepresentable {
    let found: (String) -> Bool
    func makeUIViewController(context: Context) -> Scanner { Scanner(found) }
    func updateUIViewController(_ c: Scanner, context: Context) {}

    final class Scanner: UIViewController, AVCaptureMetadataOutputObjectsDelegate {
        private let found: (String) -> Bool
        private let camera = AVCaptureSession()
        private let queue = DispatchQueue(label: "yremote.camera")
        private var preview: AVCaptureVideoPreviewLayer?
        private var over = false
        init(_ f: @escaping (String) -> Bool) { found = f; super.init(nibName: nil, bundle: nil) }
        required init?(coder: NSCoder) { nil }

        override func viewDidLoad() {
            super.viewDidLoad()
            view.backgroundColor = .black
            guard let d = AVCaptureDevice.default(for: .video), let i = try? AVCaptureDeviceInput(device: d), camera.canAddInput(i) else { return }
            camera.addInput(i)
            let o = AVCaptureMetadataOutput()
            guard camera.canAddOutput(o) else { return }
            camera.addOutput(o)
            o.setMetadataObjectsDelegate(self, queue: .main)
            o.metadataObjectTypes = [.qr]
            let p = AVCaptureVideoPreviewLayer(session: camera)
            p.videoGravity = .resizeAspectFill
            view.layer.addSublayer(p)
            preview = p
            queue.async { [camera] in camera.startRunning() }
        }
        override func viewDidLayoutSubviews() {
            super.viewDidLayoutSubviews()
            preview?.frame = view.bounds
            let turn: CGFloat = switch view.window?.windowScene?.interfaceOrientation { case .landscapeRight: 0; case .landscapeLeft: 180; case .portraitUpsideDown: 270; default: 90 }
            if let c = preview?.connection, c.isVideoRotationAngleSupported(turn) { c.videoRotationAngle = turn }
        }
        override func viewWillDisappear(_ a: Bool) { super.viewWillDisappear(a); queue.async { [camera] in camera.stopRunning() } }

        func metadataOutput(_ o: AVCaptureMetadataOutput, didOutput objects: [AVMetadataObject], from c: AVCaptureConnection) {
            for s in objects.compactMap({ ($0 as? AVMetadataMachineReadableCodeObject)?.stringValue }) where !over && found(s) { over = true }
        }
    }
}
