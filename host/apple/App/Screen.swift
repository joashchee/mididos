// SPDX-License-Identifier: GPL-2.0-or-later
// The DOS screen: shows the picture, and takes the keyboard and mouse (or touches) for the program.
import SwiftUI

#if os(macOS)
import AppKit

struct Screen: NSViewRepresentable {
    let session: Session

    func makeNSView(context: Context) -> ScreenView {
        let view = ScreenView()
        session.show = { [weak view] image in view?.layer?.contents = image }
        return view
    }

    func updateNSView(_ view: ScreenView, context: Context) {}
}

final class ScreenView: NSView {
    override init(frame: NSRect) {
        super.init(frame: frame)
        wantsLayer = true
        layer?.backgroundColor = NSColor.black.cgColor
        layer?.magnificationFilter = .nearest
        layer?.contentsGravity = .resize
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

    private func moved(_ event: NSEvent) { mm_send_mouse_move(Int32(event.deltaX), Int32(event.deltaY)) }
    override func mouseMoved(with event: NSEvent) { moved(event) }
    override func mouseDragged(with event: NSEvent) { moved(event) }
    override func rightMouseDragged(with event: NSEvent) { moved(event) }
    override func mouseDown(with event: NSEvent) { window?.makeFirstResponder(self); mm_send_mouse_button(0, true) }
    override func mouseUp(with event: NSEvent) { mm_send_mouse_button(0, false) }
    override func rightMouseDown(with event: NSEvent) { mm_send_mouse_button(1, true) }
    override func rightMouseUp(with event: NSEvent) { mm_send_mouse_button(1, false) }
}

#else
import UIKit

struct Screen: UIViewRepresentable {
    let session: Session
    @Binding var keyboard: Bool

    func makeUIView(context: Context) -> ScreenView {
        let view = ScreenView()
        session.show = { [weak view] image in view?.layer.contents = image }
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
        layer.magnificationFilter = .nearest
        addGestureRecognizer(UIPanGestureRecognizer(target: self, action: #selector(pan)))
        addGestureRecognizer(UITapGestureRecognizer(target: self, action: #selector(tap)))
        let two = UITapGestureRecognizer(target: self, action: #selector(twoFingerTap))
        two.numberOfTouchesRequired = 2
        addGestureRecognizer(two)
    }

    required init?(coder: NSCoder) { nil }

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
