// The panels below the picture on a device on its side (Panels.swift says which and how high): the keyboard of an upright device, a strip of useful keys, a piano that plays
// into the DOS program as a connected MIDI keyboard does, and a gamepad whose buttons are keys of the person's choice.
import SwiftUI
import UIKit

struct PanelView: View {
    let panel: Panel, kind: Panel?, height: CGFloat, program: String
    var body: some View {
        Group {
            switch panel {
            case .keyboard: Keyboard()
            case .keys: KeyStrip(rows: Array(PanelKey.strip(kind).prefix(height >= 88 ? 2 : 1)))
            case .piano: PianoPanel()
            case .pad: PadPanel(program: program)
            default: EmptyView()
            }
        }
        .frame(maxWidth: .infinity).frame(height: min(height, panel.most))
        .frame(height: height, alignment: .bottom)                      // near the hands
    }
}

/// The panel is chosen here; the choice is kept for each program.
struct PanelMenu: View {
    @Binding var wanted: Panel
    let shown: Panel
    var body: some View {
        Menu {
            Picker("Below the picture", selection: $wanted) { ForEach(Panel.allCases, id: \.self) { Label($0.name, systemImage: $0.picture).tag($0) } }
        } label: { Image(systemName: shown == .off ? "rectangle.bottomthird.inset.filled" : shown.picture).frame(minWidth: 24, minHeight: 28) }
            .buttonStyle(.bordered).accessibilityLabel("Panel below the picture").accessibilityValue(wanted == .automatic ? "Automatic: \(shown.name)" : wanted.name)
    }
}

struct KeyStrip: View {
    @EnvironmentObject var session: Session
    let rows: [[PanelKey]]
    var body: some View {
        VStack(spacing: 0) { ForEach(rows.indices, id: \.self) { r in HStack(spacing: 0) { ForEach(rows[r], id: \.self) { k in CapView(name: k.name, lit: false) { session.key(k.code, $0) } } } } }
            .background(Color(white: 0.1))
    }
}

// ---- the gamepad
struct PadPanel: View {
    @EnvironmentObject var session: Session
    let program: String
    @State private var keys = PanelKey.buttons
    @State private var setting = false
    private var kept: String { "pad." + program }
    var body: some View {
        GeometryReader { area in
            let side = min(area.size.height - 8, area.size.width * 0.38, 230), small = max(30, side * 0.24)
            HStack {
                Cross(size: side)
                Spacer(minLength: 4)
                VStack(spacing: 8) {
                    HStack(spacing: 8) { button(4, "", small * 1.9, small); button(5, "", small * 1.9, small) }
                    Button { setting.toggle() } label: { Text(setting ? "Done" : "Set keys").font(.caption2).frame(minHeight: 22) }.buttonStyle(.bordered)
                }
                Spacer(minLength: 4)
                ZStack {                                            // A below, B right, X left, Y above
                    button(0, "A", side * 0.36, side * 0.36).offset(y: side * 0.31)
                    button(1, "B", side * 0.36, side * 0.36).offset(x: side * 0.31)
                    button(2, "X", side * 0.36, side * 0.36).offset(x: -side * 0.31)
                    button(3, "Y", side * 0.36, side * 0.36).offset(y: -side * 0.31)
                }
                .frame(width: side, height: side)
            }
            .padding(.horizontal, 12).frame(width: area.size.width, height: area.size.height)
        }
        .onAppear { keys = PanelKey.kept(UserDefaults.standard.string(forKey: kept)) }
    }
    @ViewBuilder private func button(_ i: Int, _ letter: String, _ w: CGFloat, _ h: CGFloat) -> some View {
        if setting {
            Menu { Picker(letter.isEmpty ? "Key" : "Key of \(letter)", selection: Binding(get: { keys[i] }, set: { keys[i] = $0; UserDefaults.standard.set(PanelKey.keep(keys), forKey: kept) })) { ForEach(PanelKey.choices, id: \.self) { Text($0.name).tag($0) } } }
                label: { face(letter, keys[i].name, false, w, h).overlay(Capsule().stroke(Color.accentColor, lineWidth: 2)) }
        } else { PadButton(w: w, h: h, name: keys[i].name, change: { session.key(keys[i].code, $0) }) { face(letter, keys[i].name, $0, w, h) } }
    }
    private func face(_ letter: String, _ key: String, _ down: Bool, _ w: CGFloat, _ h: CGFloat) -> some View {
        VStack(spacing: 0) { if !letter.isEmpty { Text(letter).font(.system(size: h * 0.36, weight: .bold)) }; Text(key).font(.system(size: max(10, h * (letter.isEmpty ? 0.42 : 0.2)))).lineLimit(1).minimumScaleFactor(0.6) }
            .foregroundStyle(.white).frame(width: w, height: h).background(Capsule().fill(down ? Color.accentColor : Color(white: 0.27)))
    }
}
/// Held for as long as the finger is on it, and let go when it disappears.
struct PadButton<Face: View>: View {
    let w: CGFloat, h: CGFloat, name: String, change: (Bool) -> Void
    @ViewBuilder let face: (Bool) -> Face
    @GestureState private var down = false
    var body: some View {
        face(down).contentShape(Capsule()).gesture(DragGesture(minimumDistance: 0).updating($down) { _, s, _ in s = true })
            .onChange(of: down) { change($0) }.onDisappear { if down { change(false) } }
            .accessibilityLabel(name).accessibilityAddTraits(.isKeyboardKey).accessibilityAction { change(true); DispatchQueue.main.asyncAfter(deadline: .now() + 0.05) { change(false) } }
    }
}
/// The cross: one finger, eight ways, and it may slide from one to the next.
struct Cross: View {
    @EnvironmentObject var session: Session
    let size: CGFloat
    @GestureState private var at: CGPoint?
    @State private var held: Set<Int32> = []
    var body: some View {
        ZStack {
            Circle().fill(Color(white: 0.16))
            ForEach([PanelKey.up, .down, .left, .right], id: \.self) { k in
                Text(k.name).font(.system(size: size * 0.17, weight: .bold)).foregroundStyle(.white).frame(width: size * 0.3, height: size * 0.3)
                    .background(RoundedRectangle(cornerRadius: 8).fill(held.contains(k.code) ? Color.accentColor : Color(white: 0.27)))
                    .offset(x: k == .left ? -size * 0.32 : k == .right ? size * 0.32 : 0, y: k == .up ? -size * 0.32 : k == .down ? size * 0.32 : 0)
            }
        }
        .frame(width: size, height: size).contentShape(Circle())
        .gesture(DragGesture(minimumDistance: 0).updating($at) { v, s, _ in s = v.location })
        .onChange(of: at) { p in hold(p.map { PanelKey.arrows($0.x - size / 2, $0.y - size / 2, radius: size / 2) } ?? []) }
        .onDisappear { hold([]) }
        .accessibilityElement().accessibilityLabel("Arrows").accessibilityAdjustableAction { session.tap($0 == .increment ? PanelKey.up.code : PanelKey.down.code) }
    }
    private func hold(_ now: Set<Int32>) {
        held.subtracting(now).forEach { session.key($0, false) }; now.subtracting(held).forEach { session.key($0, true) }
        if held != now { held = now }
    }
}

// ---- the piano
struct PianoPanel: View {
    @EnvironmentObject var session: Session
    @AppStorage("piano.first") private var first = 48
    @State private var sustain = false
    var body: some View {
        HStack(spacing: 6) {
            VStack(spacing: 4) {
                HStack(spacing: 4) { shift("\u{2212}", -1); shift("+", 1) }
                Text("C\(first / 12 - 1)").font(.caption.monospaced()).foregroundStyle(.secondary)
                Button { sustain.toggle(); session.midiIn([0xB0, 64, sustain ? 127 : 0]) } label: { Text("Sustain").font(.caption2).lineLimit(1).minimumScaleFactor(0.7).frame(minWidth: 40, minHeight: 24) }
                    .buttonStyle(.bordered).tint(sustain ? .accentColor : nil).accessibilityValue(sustain ? "on" : "off")
            }
            .frame(width: 76)
            PianoSurface(first: first, session: session).clipShape(RoundedRectangle(cornerRadius: 4))
        }
        .padding(.vertical, 4)
        .onDisappear { if sustain { session.midiIn([0xB0, 64, 0]) } }
    }
    private func shift(_ name: String, _ by: Int) -> some View {
        Button { first = PianoKeys.octave(first, by: by) } label: { Text(name).frame(minWidth: 14, minHeight: 24) }.buttonStyle(.bordered).disabled(PianoKeys.octave(first, by: by) == first).accessibilityLabel(by > 0 ? "Octave up" : "Octave down")
    }
}
struct PianoSurface: UIViewRepresentable {
    let first: Int, session: Session
    func makeUIView(context: Context) -> Keys { let v = Keys(); v.isMultipleTouchEnabled = true; v.contentMode = .redraw; v.backgroundColor = .black; v.session = session; v.first = first; v.isAccessibilityElement = true; v.accessibilityLabel = "Piano"; v.accessibilityTraits = .allowsDirectInteraction; return v }
    func updateUIView(_ v: Keys, context: Context) { if v.first != first { v.letGo(); v.first = first; v.setNeedsDisplay() } }
    static func dismantleUIView(_ v: Keys, coordinator: ()) { v.letGo() }

    final class Keys: UIView {
        weak var session: Session?
        var first = 48
        private var notes: [UITouch: Int] = [:]                 // a finger's note; two fingers may be on one key
        private var keys: PianoKeys { PianoKeys(size: bounds.size, first: first) }
        private var front: NSObjectProtocol?
        override func didMoveToWindow() {
            super.didMoveToWindow(); if let f = front { NotificationCenter.default.removeObserver(f); front = nil }
            guard window != nil else { letGo(); return }
            front = NotificationCenter.default.addObserver(forName: UIApplication.willResignActiveNotification, object: nil, queue: .main) { [weak self] _ in self?.letGo() }
        }
        func letGo() { Set(notes.values).forEach { off($0) }; notes = [:]; setNeedsDisplay() }
        private func off(_ n: Int) { session?.midiIn([0x80, UInt8(n), 64]) }
        private func move(_ t: UITouch, to n: Int?, _ p: CGPoint) {
            let was = notes[t]; guard was != n else { return }
            notes[t] = n
            if let was, !notes.values.contains(was) { off(was) }
            if let n, notes.values.filter({ $0 == n }).count == 1 { session?.midiIn([0x90, UInt8(n), UInt8(keys.velocity(at: p))]) }
            setNeedsDisplay()
        }
        override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { let p = $0.location(in: self); move($0, to: keys.note(at: p), p) } }
        override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { let p = $0.location(in: self); move($0, to: keys.note(at: p), p) } }
        override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { move($0, to: nil, .zero) } }
        override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { move($0, to: nil, .zero) } }
        override func draw(_ rect: CGRect) {
            let k = keys, down = Set(notes.values), lit = tintColor ?? .systemBlue
            for i in 0..<k.whites where k.note(white: i) <= 127 {
                let n = k.note(white: i), r = CGRect(x: CGFloat(i) * k.wide, y: 0, width: k.wide, height: bounds.height).insetBy(dx: 0.75, dy: 0)
                (down.contains(n) ? lit : UIColor(white: 0.94, alpha: 1)).setFill(); UIBezierPath(roundedRect: r, byRoundingCorners: [.bottomLeft, .bottomRight], cornerRadii: CGSize(width: 4, height: 4)).fill()
                if n % 12 == 0 { ("C\(n / 12 - 1)" as NSString).draw(at: CGPoint(x: r.minX + 4, y: r.maxY - 16), withAttributes: [.font: UIFont.systemFont(ofSize: 11), .foregroundColor: UIColor(white: 0.4, alpha: 1)]) }
            }
            for b in k.blacks { (down.contains(b.note) ? lit : UIColor(white: 0.08, alpha: 1)).setFill(); UIBezierPath(roundedRect: k.rect(black: b.after), byRoundingCorners: [.bottomLeft, .bottomRight], cornerRadii: CGSize(width: 3, height: 3)).fill() }
        }
    }
}
