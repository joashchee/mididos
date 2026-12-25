// The picture's way to the screen: the machine draws into a surface the screen shows as it is, with no copy and no view worked out in between.
import IOSurface
import UIKit

final class Display {
    private var surfaces: [IOSurface] = [], next = 0
    private let lock = NSLock()
    private var ready: (IOSurface, CGSize)?, asked = false
    weak var view: UIView? { didSet { show(last) } }       // the main thread's
    private var last: (IOSurface, CGSize)?

    init() {
        let w = Int(MACHINE_W), h = Int(MACHINE_H), row = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, w * 4)
        for _ in 0..<3 {
            if let s = IOSurface(properties: [.width: w, .height: h, .bytesPerElement: 4, .bytesPerRow: row, .allocSize: row * h, .pixelFormat: 0x42475241 /* BGRA */]) { surfaces.append(s) }
        }
    }
    /// On the machine's thread. Gives the picture's size.
    func take(_ m: OpaquePointer) -> CGSize? {
        guard surfaces.count == 3 else { return nil }
        let s = surfaces[next]; next = (next + 1) % 3
        var w: Int32 = 0, h: Int32 = 0
        s.lock(options: [], seed: nil)
        let good = machine_picture_to(m, s.baseAddress, Int32(s.bytesPerRow), &w, &h)
        s.unlock(options: [], seed: nil)
        guard good else { return nil }
        let size = CGSize(width: Int(w), height: Int(h))
        lock.lock(); ready = (s, size); let ask = !asked; asked = true; lock.unlock()
        if ask { DispatchQueue.main.async { [self] in lock.lock(); let r = ready; asked = false; lock.unlock(); last = r; show(r) } }
        return size
    }
    func clear() { last = nil; view?.layer.contents = nil }
    private func show(_ p: (IOSurface, CGSize)?) {
        guard let p, let layer = view?.layer else { return }
        CATransaction.begin(); CATransaction.setDisableActions(true)
        layer.isOpaque = true; layer.magnificationFilter = .nearest; layer.minificationFilter = .linear; layer.contentsGravity = .resize
        layer.contentsRect = CGRect(x: 0, y: 0, width: p.1.width / CGFloat(MACHINE_W), height: p.1.height / CGFloat(MACHINE_H))
        layer.contents = p.0
        CATransaction.commit()
    }
}
