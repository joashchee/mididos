// SPDX-License-Identifier: GPL-2.0-or-later
// The DOS screen: shows the picture, and takes the keyboard and mouse (or touches) for the program.
import SwiftUI

/// Where the picture goes in a view `size` points large that has `scale` pixels to a point. A 640x480 picture (the cell screen,
/// and pixel programs in that mode) is shown only at whole multiples of its size, so that every cell is 8k by 16k pixels; any
/// other fills a 4:3 area, as does 640x480 in a view too small for it.
func pictureFrame(_ image: CGImage?, in size: CGSize, scale: CGFloat) -> CGRect {
    var fit = CGSize(width: min(size.width, size.height * 4 / 3), height: min(size.height, size.width * 3 / 4))
    if let image, image.width == 640, image.height == 480 {
        let times = (min(size.width * scale / 640, size.height * scale / 480) + 0.001).rounded(.down)
        if times >= 1 { fit = CGSize(width: 640 * times / scale, height: 480 * times / scale) }
    }
    // the corner on a whole pixel
    let x = ((size.width - fit.width) / 2 * scale).rounded(.down) / scale
    let y = ((size.height - fit.height) / 2 * scale).rounded(.down) / scale
    return CGRect(origin: CGPoint(x: x, y: y), size: fit)
}

#if os(macOS)
import AppKit

struct Screen: NSViewRepresentable {
    let session: Session

    func makeNSView(context: Context) -> ScreenView {
        let view = ScreenView()
        session.show = { [weak view] image in view?.show(image) }
        return view
    }

    func updateNSView(_ view: ScreenView, context: Context) {}
}

final class ScreenView: NSView {
    override init(frame: NSRect) {
        super.init(frame: frame)
        wantsLayer = true
        layer?.backgroundColor = NSColor.black.cgColor
        picture.magnificationFilter = .nearest
        picture.contentsGravity = .resize
        layer?.addSublayer(picture)
    }

    private let picture = CALayer()
    private var image: CGImage?
    /// The window has been given its steps.
    private var stepped = false

    func show(_ image: CGImage) {
        self.image = image
        place()
        step()
    }

    private func place() {
        CATransaction.begin()
        CATransaction.setDisableActions(true)          // no sliding or fading from one frame to the next
        picture.frame = pictureFrame(image, in: bounds.size, scale: window?.backingScaleFactor ?? 1)
        picture.contents = image
        CATransaction.commit()
        if picture.frame != pointed {
            pointed = picture.frame
            window?.invalidateCursorRects(for: self)
        }
    }

    /// The picture's place when the pointer's was last worked out.
    private var pointed = CGRect.zero
    private static let noPointer = NSCursor(image: NSImage(size: NSSize(width: 16, height: 16)), hotSpot: .zero)

    /// The Mac's pointer is not shown over the picture: the DOS one is there.
    override func resetCursorRects() {
        if image != nil { addCursorRect(picture.frame, cursor: Self.noPointer) }
    }

    /// Once a 640x480 picture is there, the window takes the size that fits it exactly and then resizes in those steps only.
    private func step() {
        guard !stepped, let window, image?.width == 640, image?.height == 480, !window.styleMask.contains(.fullScreen),
              let content = window.contentView?.frame.size, bounds.width > 0 else { return }
        stepped = true
        let scale = window.backingScaleFactor
        let unit = CGSize(width: 640 / scale, height: 480 / scale)
        let chrome = CGSize(width: content.width - bounds.width, height: content.height - bounds.height)
        // not below the window's own smallest size, 640x480 points
        let fits = (min(bounds.width / unit.width, bounds.height / unit.height) + 0.001).rounded(.down)
        let times = max(fits, scale.rounded(.up))
        window.setContentSize(CGSize(width: chrome.width + unit.width * times, height: chrome.height + unit.height * times))
        window.contentResizeIncrements = unit
    }

    override func layout() {
        super.layout()
        place()
        step()
    }
    override func viewDidChangeBackingProperties() {
        super.viewDidChangeBackingProperties()
        stepped = false
        place()
        step()
    }
    override func viewWillMove(toWindow newWindow: NSWindow?) {
        super.viewWillMove(toWindow: newWindow)
        if newWindow == nil, stepped { window?.contentResizeIncrements = NSSize(width: 1, height: 1) }
    }

    required init?(coder: NSCoder) { nil }

    override var acceptsFirstResponder: Bool { true }
    override func viewDidMoveToWindow() {
        window?.makeFirstResponder(self)
        window?.acceptsMouseMovedEvents = true
    }
    override func resignFirstResponder() -> Bool {
        mm_release_all()
        return true
    }

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        trackingAreas.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: bounds, options: [.mouseMoved, .activeInKeyWindow, .inVisibleRect], owner: self))
    }

    override func keyDown(with event: NSEvent) {
        if !event.isARepeat, let key = Key.mac[event.keyCode] { mm_send_key(key, true) }
    }
    override func keyUp(with event: NSEvent) {
        if let key = Key.mac[event.keyCode] { mm_send_key(key, false) }
    }
    override func flagsChanged(with event: NSEvent) {
        guard let key = Key.mac[event.keyCode] else { return }
        let flag: NSEvent.ModifierFlags
        switch key {
        case Key.shift, Key.rightShift: flag = .shift
        case Key.control, Key.rightControl: flag = .control
        case Key.alt, Key.rightAlt: flag = .option
        default: flag = .capsLock
        }
        mm_send_key(key, event.modifierFlags.contains(flag))
    }

    /// The DOS pointer goes where the Mac's is; outside the picture it waits at the edge.
    private func moved(_ event: NSEvent) {
        let at = convert(event.locationInWindow, from: nil), frame = picture.frame
        guard frame.width > 0, frame.height > 0 else { return }
        mm_send_mouse_at((at.x - frame.minX) / frame.width, (frame.maxY - at.y) / frame.height)
    }
    override func mouseMoved(with event: NSEvent) { moved(event) }
    override func mouseDragged(with event: NSEvent) { moved(event) }
    override func rightMouseDragged(with event: NSEvent) { moved(event) }
    override func mouseDown(with event: NSEvent) { window?.makeFirstResponder(self); moved(event); mm_send_mouse_button(0, true) }
    override func mouseUp(with event: NSEvent) { mm_send_mouse_button(0, false) }
    override func rightMouseDown(with event: NSEvent) { moved(event); mm_send_mouse_button(1, true) }
    override func rightMouseUp(with event: NSEvent) { mm_send_mouse_button(1, false) }
}

#else
import UIKit

struct Screen: UIViewRepresentable {
    let session: Session
    @Binding var keyboard: Bool

    func makeUIView(context: Context) -> ScreenView {
        let view = ScreenView()
        session.show = { [weak view] image in view?.show(image) }
        return view
    }

    func updateUIView(_ view: ScreenView, context: Context) {
        view.softKeyboard = keyboard
    }
}

/// A drag moves the mouse, a tap is its left button, a tap with two fingers its right. A hardware keyboard works as it is.
final class ScreenView: UIView, UIKeyInput {
    /// Off, the view still hears a hardware keyboard but shows no keyboard of its own.
    var softKeyboard = false {
        didSet { if softKeyboard != oldValue { reloadInputViews() } }
    }
    private let nothing = UIView()
    override var inputView: UIView? { softKeyboard ? nil : nothing }

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .black
        picture.magnificationFilter = .nearest
        picture.contentsGravity = .resize
        layer.addSublayer(picture)
        addGestureRecognizer(UIPanGestureRecognizer(target: self, action: #selector(pan)))
        addGestureRecognizer(UITapGestureRecognizer(target: self, action: #selector(tap)))
        let two = UITapGestureRecognizer(target: self, action: #selector(twoFingerTap))
        two.numberOfTouchesRequired = 2
        addGestureRecognizer(two)
    }

    required init?(coder: NSCoder) { nil }

    private let picture = CALayer()
    private var image: CGImage?

    func show(_ image: CGImage) {
        self.image = image
        place()
    }

    private func place() {
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        picture.frame = pictureFrame(image, in: bounds.size, scale: traitCollection.displayScale)
        picture.contents = image
        CATransaction.commit()
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        place()
    }

    override var canBecomeFirstResponder: Bool { true }
    override func didMoveToWindow() { if window != nil { becomeFirstResponder() } }

    @objc private func pan(_ gesture: UIPanGestureRecognizer) {
        let moved = gesture.translation(in: self)
        mm_send_mouse_move(Int32(moved.x), Int32(moved.y))
        // keep the part of a point that was not sent
        gesture.setTranslation(CGPoint(x: moved.x - moved.x.rounded(.towardZero), y: moved.y - moved.y.rounded(.towardZero)), in: self)
    }

    private func click(_ button: Int32) {
        becomeFirstResponder()
        mm_send_mouse_button(button, true)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.08) { mm_send_mouse_button(button, false) }
    }
    @objc private func tap() { click(0) }
    @objc private func twoFingerTap() { click(1) }

    var hasText: Bool { true }
    var autocorrectionType: UITextAutocorrectionType = .no
    var autocapitalizationType: UITextAutocapitalizationType = .none
    var smartQuotesType: UITextSmartQuotesType = .no
    var smartDashesType: UITextSmartDashesType = .no
    var keyboardType: UIKeyboardType = .asciiCapable

    func insertText(_ text: String) {
        // one key after another, each held long enough for a program that looks once a frame
        for (n, c) in text.enumerated() {
            guard let typed = Key.typing(c) else { continue }
            let at = DispatchTime.now() + Double(n) * 0.08
            DispatchQueue.main.asyncAfter(deadline: at) {
                if typed.shifted { mm_send_key(Key.shift, true) }
                mm_send_key(typed.key, true)
            }
            DispatchQueue.main.asyncAfter(deadline: at + 0.05) {
                mm_send_key(typed.key, false)
                if typed.shifted { mm_send_key(Key.shift, false) }
            }
        }
    }

    func deleteBackward() { press(Key.backspace) }

    private func press(_ key: UInt32) {
        mm_send_key(key, true)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.05) { mm_send_key(key, false) }
    }

    private func hardware(_ presses: Set<UIPress>, down: Bool) -> Set<UIPress> {
        presses.filter { press in
            guard let usage = press.key?.keyCode.rawValue, let key = Key.hid(usage) else { return true }
            mm_send_key(key, down)
            return false
        }
    }
    override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let others = hardware(presses, down: true)
        if !others.isEmpty { super.pressesBegan(others, with: event) }
    }
    override func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let others = hardware(presses, down: false)
        if !others.isEmpty { super.pressesEnded(others, with: event) }
    }
    override func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        mm_release_all()
        super.pressesCancelled(presses, with: event)
    }
}

/// The keys a touch keyboard does not have.
struct KeyBar: View {
    @State private var held: Set<UInt32> = []

    var body: some View {
        ScrollView(.horizontal, showsIndicators: false) {
            HStack(spacing: 6) {
                key("Esc", Key.escape)
                key("Tab", Key.tab)
                toggle("Ctrl", Key.control)
                toggle("Alt", Key.alt)
                toggle("Shift", Key.shift)
                key("←", Key.left)
                key("↑", Key.up)
                key("↓", Key.down)
                key("→", Key.right)
                key("Enter", Key.enter)
                key("Space", Key.space)
                ForEach(1...12, id: \.self) { key("F\($0)", Key.f($0)) }
                key("PgUp", Key.pageUp)
                key("PgDn", Key.pageDown)
                key("Home", Key.home)
                key("End", Key.end)
            }
            .padding(.horizontal, 8)
        }
    }

    private func key(_ label: String, _ code: UInt32) -> some View {
        Button(label) {
            mm_send_key(code, true)
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.08) { mm_send_key(code, false) }
        }
        .buttonStyle(.bordered)
    }

    /// Stays down until touched again.
    private func toggle(_ label: String, _ code: UInt32) -> some View {
        Button(label) {
            let down = !held.contains(code)
            if down { held.insert(code) } else { held.remove(code) }
            mm_send_key(code, down)
        }
        .buttonStyle(.bordered)
        .tint(held.contains(code) ? .orange : nil)
    }
}
#endif
