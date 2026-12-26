// What stands below the picture when the device is on its side: which panel, how high, and what its keys are. The views are in PanelViews.swift.
// No UIKit, so that tests/panels_test.swift runs it on a computer.
import CoreGraphics
import Foundation

enum Panel: String, CaseIterable {
    case automatic, keyboard, keys, piano, pad, off
    var name: String {
        switch self { case .automatic: return "Automatic"; case .keyboard: return "Keyboard"; case .keys: return "Useful keys"; case .piano: return "Piano (MIDI)"; case .pad: return "Gamepad"; case .off: return "Nothing" }
    }
    var picture: String {
        switch self { case .automatic: return "wand.and.stars"; case .keyboard: return "keyboard"; case .keys: return "rectangle.grid.3x2"; case .piano: return "pianokeys"; case .pad: return "gamecontroller"; case .off: return "rectangle" }
    }
    /// The least height it can be used at, and the most that does it any good.
    var least: CGFloat { switch self { case .keyboard: return 224; case .pad: return 132; case .piano: return 96; case .keys: return 48; default: return 0 } }
    var most: CGFloat { switch self { case .keyboard: return 360; case .pad: return 260; case .piano: return 260; case .keys: return 112; default: return 0 } }

    struct Place: Equatable { let panel: Panel, height: CGFloat, picture: CGSize }
    /// `picture`: what is shown, in its own pixels; `kind`: the panel this program is best with, if it is known (piano or pad).
    /// Automatic takes only what the picture leaves. One the person chose gets the room it needs, and the picture is smaller for it.
    static func place(_ wanted: Panel, kind: Panel?, in area: CGSize, picture p: CGSize, grain: CGFloat = 1) -> Place {
        func fit(_ height: CGFloat) -> CGSize {
            let s = max(0, min(area.width / max(p.width, 1), height / max(p.height, 1)))
            return CGSize(width: (p.width * s * grain + 0.001).rounded(.down) / grain, height: (p.height * s * grain + 0.001).rounded(.down) / grain)
        }
        let whole = fit(area.height), room = area.height - whole.height
        var panel = wanted
        if wanted == .automatic { panel = [kind, .keyboard, .keys].compactMap { $0 }.first { room >= $0.least } ?? .off }
        guard panel != .off else { return Place(panel: .off, height: 0, picture: whole) }
        // the picture keeps nearly half of a small screen, whatever is below it
        let height = room >= panel.least ? room : min(panel.least, area.height * 0.55)
        return Place(panel: panel, height: height, picture: room >= panel.least ? whole : fit(area.height - height))
    }
}

/// A key for a strip or a gamepad's button.
struct PanelKey: Equatable, Hashable {
    let name: String, code: Int32
    static let esc = PanelKey(name: "Esc", code: 0x01), enter = PanelKey(name: "Enter", code: 0x1C), space = PanelKey(name: "Space", code: 0x39), tab = PanelKey(name: "Tab", code: 0x0F)
    static let ctrl = PanelKey(name: "Ctrl", code: 0x1D), alt = PanelKey(name: "Alt", code: 0x38), shift = PanelKey(name: "Shift", code: 0x2A)
    static let left = PanelKey(name: "\u{2190}", code: 0xE04B), up = PanelKey(name: "\u{2191}", code: 0xE048), down = PanelKey(name: "\u{2193}", code: 0xE050), right = PanelKey(name: "\u{2192}", code: 0xE04D)
    static let functions = (1...10).map { PanelKey(name: "F\($0)", code: 0x3A + Int32($0)) }
    static let letters = zip("QWERTYUIOPASDFGHJKLZXCVBNM", Array<Int32>(0x10...0x19) + Array(0x1E...0x26) + Array(0x2C...0x32)).map { PanelKey(name: String($0), code: $1) }
    static let digits = zip("1234567890", Array<Int32>(0x02...0x0B)).map { PanelKey(name: String($0), code: $1) }
    private static func letter(_ s: String) -> PanelKey { letters.first { $0.name == s }! }
    private static let moving = [PanelKey(name: "Home", code: 0xE047), PanelKey(name: "End", code: 0xE04F), PanelKey(name: "PgUp", code: 0xE049), PanelKey(name: "PgDn", code: 0xE051), PanelKey(name: "Ins", code: 0xE052), PanelKey(name: "Del", code: 0xE053)]

    /// The strip's rows: the second is shown when there is height for it.
    static func strip(_ kind: Panel?) -> [[PanelKey]] {
        switch kind {
        case .pad: return [[left, up, down, right, ctrl, alt, space, shift, enter, letter("Y"), letter("N"), esc], functions]
        case .piano: return [[esc, space] + functions, moving + [tab, left, up, down, right, enter]]
        default: return [[esc] + functions + [tab], moving + [left, up, down, right, space, enter]]
        }
    }
    /// What a gamepad's button may be.
    static let choices = [ctrl, alt, space, shift, enter, esc, tab] + functions + digits + letters
    /// A, B, X, Y and the two small ones: fire, strafe or jump, open, run; as most games of the time have it.
    static let buttons = [ctrl, alt, space, shift, enter, esc]
    static func kept(_ s: String?) -> [PanelKey] {
        let c = (s ?? "").split(separator: ",").compactMap { Int32($0) }.compactMap { n in choices.first { $0.code == n } }
        return c.count == buttons.count ? c : buttons
    }
    static func keep(_ k: [PanelKey]) -> String { k.map { String($0.code) }.joined(separator: ",") }
    /// The arrows for a finger on the cross, from its middle: eight ways, and none in the very middle.
    static func arrows(_ x: CGFloat, _ y: CGFloat, radius: CGFloat) -> Set<Int32> {
        guard hypot(x, y) > radius * 0.22 else { return [] }
        let a = atan2(y, x), step = Int((a / (.pi / 4)).rounded())
        switch (step + 8) % 8 { case 0: return [right.code]; case 1: return [right.code, down.code]; case 2: return [down.code]; case 3: return [left.code, down.code]
        case 4: return [left.code]; case 5: return [left.code, up.code]; case 6: return [up.code]; default: return [right.code, up.code] }
    }
}

/// Where a piano's keys are, and which one a finger is on.
struct PianoKeys: Equatable {
    let size: CGSize, first: Int                         // the lowest note: always a C
    static let white = [0, 2, 4, 5, 7, 9, 11], black = [1, 3, 6, 8, 10]
    /// As many white keys as are wide enough for a finger, 8 at least; all of them end by note 127.
    var whites: Int { max(8, min(Int(size.width / 40), 36)) }
    var wide: CGFloat { size.width / CGFloat(whites) }
    var deep: CGFloat { size.height * 0.62 }
    func note(white i: Int) -> Int { first + i / 7 * 12 + Self.white[i % 7] }
    /// The black keys: after which white one, and the note.
    var blacks: [(after: Int, note: Int)] { (0..<whites - 1).compactMap { i in let n = note(white: i) + 1; return Self.black.contains(n % 12) && n <= 127 ? (i, n) : nil } }
    func rect(black after: Int) -> CGRect { CGRect(x: wide * (CGFloat(after) + 1) - wide * 0.3, y: 0, width: wide * 0.6, height: deep) }
    func note(at p: CGPoint) -> Int? {
        guard p.x >= 0, p.x < size.width, p.y >= -20, p.y < size.height + 20 else { return nil }
        if p.y < deep, let b = blacks.first(where: { rect(black: $0.after).contains(CGPoint(x: p.x, y: max(p.y, 0))) }) { return b.note }
        let n = note(white: min(whites - 1, Int(p.x / wide))); return n <= 127 ? n : nil
    }
    /// Louder nearer to the player, as on glass there is nothing else to go by.
    func velocity(at p: CGPoint) -> Int { max(40, min(120, 40 + Int(80 * p.y / max(size.height, 1)))) }
    static func octave(_ first: Int, by d: Int) -> Int { max(0, min(96, first + d * 12)) }
}
