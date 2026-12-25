// The picture onto a Metal layer: the decoder's CVPixelBuffer as a texture (no copy), one quad where the engine says.
import CoreVideo
import Metal
import QuartzCore

final class Painter {
    let layer: CAMetalLayer
    private let queue: MTLCommandQueue
    private let pipe: MTLRenderPipelineState
    private var cache: CVMetalTextureCache?
    private(set) var picture: CVPixelBuffer?
    private var texture: CVMetalTexture?
    private let lock = NSLock()
    private var flying = 0            // drawables given and not on the glass yet: at two, wait (nextDrawable would block)

    init?(layer: CAMetalLayer) {
        guard let d = MTLCreateSystemDefaultDevice(), let q = d.makeCommandQueue(), let lib = try? d.makeLibrary(source: Self.shader, options: nil) else { return nil }
        let r = MTLRenderPipelineDescriptor()
        r.vertexFunction = lib.makeFunction(name: "corner")
        r.fragmentFunction = lib.makeFunction(name: "pixel")
        r.colorAttachments[0].pixelFormat = .bgra8Unorm
        guard let p = try? d.makeRenderPipelineState(descriptor: r) else { return nil }
        self.layer = layer
        queue = q
        pipe = p
        layer.device = d
        layer.pixelFormat = .bgra8Unorm
        layer.framebufferOnly = true
        layer.isOpaque = true
        // (three drawables, as made: with two a picture was on the glass 41 ms after it was decoded, with three 18; iPhone 16 Pro, 2026-12-25)
        layer.allowsNextDrawableTimeout = true
        CVMetalTextureCacheCreate(nil, nil, d, nil, &cache)
    }

    func take(_ b: CVPixelBuffer) {
        var t: CVMetalTexture?
        guard let cache, CVMetalTextureCacheCreateTextureFromImage(nil, cache, b, nil, .bgra8Unorm, CVPixelBufferGetWidth(b), CVPixelBufferGetHeight(b), 0, &t) == kCVReturnSuccess else { return }
        picture = b
        texture = t
    }

    /// Draws; rect in points. False: no room now, again at the next frame. shown: when it was on the glass (seconds, CACurrentMediaTime's).
    func draw(_ rect: CGRect, shown: ((CFTimeInterval) -> Void)?) -> Bool {
        let size = layer.bounds.size
        guard size.width > 0, size.height > 0 else { return true }
        lock.lock()
        let room = flying < 2
        if room { flying += 1 }
        lock.unlock()
        guard room else { return false }
        guard let dr = layer.nextDrawable(), let cmd = queue.makeCommandBuffer() else { landed(); return false }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = dr.texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 1)
        if let e = cmd.makeRenderCommandEncoder(descriptor: pass) {
            if let texture, let t = CVMetalTextureGetTexture(texture) {
                var r = SIMD4<Float>(Float(rect.minX / size.width) * 2 - 1, 1 - Float(rect.minY / size.height) * 2,
                                     Float(rect.maxX / size.width) * 2 - 1, 1 - Float(rect.maxY / size.height) * 2)
                e.setRenderPipelineState(pipe)
                e.setVertexBytes(&r, length: MemoryLayout.size(ofValue: r), index: 0)
                e.setFragmentTexture(t, index: 0)
                e.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4)
            }
            e.endEncoding()
        }
        let hold = (picture, texture)     // (until the GPU has read them)
        cmd.addCompletedHandler { [weak self] _ in
            _ = hold
            self?.landed()
        }
        if let shown {
            #if targetEnvironment(simulator)   // (no such news there: when the GPU was done)
            cmd.addCompletedHandler { _ in shown(CACurrentMediaTime()) }
            #else
            dr.addPresentedHandler { shown($0.presentedTime) }
            #endif
        }
        cmd.present(dr)
        cmd.commit()
        return true
    }

    private func landed() {
        lock.lock()
        flying -= 1
        lock.unlock()
    }

    private static let shader = """
    #include <metal_stdlib>
    using namespace metal;
    struct V { float4 at [[position]]; float2 uv; };
    vertex V corner(uint i [[vertex_id]], constant float4 &r [[buffer(0)]]) {
        V v;
        v.uv = float2(i & 1, i >> 1);
        v.at = float4(mix(r.x, r.z, v.uv.x), mix(r.y, r.w, v.uv.y), 0, 1);
        return v;
    }
    fragment float4 pixel(V v [[stage_in]], texture2d<float> t [[texture(0)]]) {
        constexpr sampler s(filter::linear, address::clamp_to_edge);
        return float4(t.sample(s, v.uv).rgb, 1);
    }
    """
}
