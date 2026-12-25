// The view that shows the picture (Display), and fingers on it as the DOS mouse. Direct: the pointer is where the finger is, and the finger is the button. Pad: the picture is a
// laptop's touch pad: a finger moves the pointer from where it was, a tap is a click, a tap and then a drag holds the button, and two
// fingers tapping are the right button.
import SwiftUI
import UIKit

struct TouchSurface: UIViewRepresentable {
    let pad: Bool
    let session: Session
    func makeUIView(context: Context) -> Surface { let v = Surface(); v.isMultipleTouchEnabled = true; v.isExclusiveTouch = false; v.session = session; v.pad = pad; session.display.view = v; return v }
    func updateUIView(_ v: Surface, context: Context) { if v.pad != pad { v.letGo(); v.pad = pad } }

    final class Surface: UIView {
        weak var session: Session?
        var pad = false
        private var fingers: Set<UITouch> = [], first: UITouch?, most = 0
        private var began = 0.0, travelled: CGFloat = 0, tapped = 0.0, holding = false
        private static let quick = 0.25, again = 0.3, still: CGFloat = 8

        func letGo() { if holding || (!pad && first != nil) { session?.mouse(buttons: 0) }; holding = false; fingers = []; first = nil; most = 0 }
        private func share(_ p: CGPoint) -> CGPoint { CGPoint(x: p.x / max(bounds.width, 1), y: p.y / max(bounds.height, 1)) }

        override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
            fingers.formUnion(touches); most = max(most, fingers.count)
            guard first == nil, let t = touches.first else { return }
            first = t; began = t.timestamp; travelled = 0
            if !pad { session?.mouse(at: share(t.location(in: self)), buttons: 1) }
            else if t.timestamp - tapped < Self.again { holding = true; session?.mouse(buttons: 1) }
        }
        override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
            guard let t = first, touches.contains(t) else { return }
            if !pad { session?.mouse(at: share(t.location(in: self)), buttons: 1); return }
            let a = t.previousLocation(in: self), b = t.location(in: self), step = hypot(b.x - a.x, b.y - a.y)
            travelled += step
            let speed = 1.2 + min(step / 12, 1.6)              // slow is exact, quick goes far
            session?.mouse(by: CGPoint(x: (b.x - a.x) / max(bounds.width, 1) * speed, y: (b.y - a.y) / max(bounds.height, 1) * speed))
        }
        override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches, taken: false) }
        override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches, taken: true) }
        private func end(_ touches: Set<UITouch>, taken: Bool) {
            fingers.subtract(touches)
            var held = false                                    // its release was the click: not another
            if let t = first, touches.contains(t) {
                if !pad { session?.mouse(at: share(t.location(in: self)), buttons: 0) }
                else if holding { held = true; holding = false; session?.mouse(buttons: 0); tapped = 0 }
                if !fingers.isEmpty { first = nil; return }     // the other finger does not take over
            }
            guard fingers.isEmpty else { return }
            if pad, !taken, !held, let t = touches.first, t.timestamp - began < Self.quick, travelled < Self.still {
                session?.click(most > 1 ? 2 : 1); tapped = most > 1 ? 0 : t.timestamp
            }
            first = nil; most = 0
        }
    }
}
