// What stands below the picture on a device on its side.
import Foundation
@main struct Tests {
    static func main() {
        var failed = 0
        func check(_ what: String, _ ok: Bool) { print((ok ? "PASS " : "FAIL ") + what); if !ok { failed += 1 } }
        let ipad = CGSize(width: 880, height: 768), phone = CGSize(width: 590, height: 393), text = CGSize(width: 720, height: 400), vga = CGSize(width: 640, height: 480), game = CGSize(width: 640, height: 400)
        func at(_ w: Panel, _ k: Panel?, _ a: CGSize, _ p: CGSize) -> Panel.Place { Panel.place(w, kind: k, in: a, picture: p) }
        check("an iPad's text screen leaves a keyboard's room", at(.automatic, nil, ipad, text).panel == .keyboard && at(.automatic, nil, ipad, text).picture.width == 880)
        check("a picture of 4 to 3 leaves a strip, or a piano", at(.automatic, nil, ipad, vga).panel == .keys && at(.automatic, .piano, ipad, vga).panel == .piano)
        check("a game gets its gamepad where there is room, and keys where not", at(.automatic, .pad, ipad, game).panel == .pad && at(.automatic, .pad, ipad, vga).panel == .keys)
        check("a phone: a strip below text, nothing below 4 to 3", at(.automatic, nil, phone, text).panel == .keys && at(.automatic, .pad, phone, vga) == .init(panel: .off, height: 0, picture: CGSize(width: 524, height: 393)))
        let chosen = at(.pad, nil, phone, vga)
        check("chosen, it gets its room and the picture is smaller", chosen.panel == .pad && chosen.height == 132 && chosen.picture == CGSize(width: 348, height: 261))
        check("automatic never makes the picture smaller", [text, vga, game].allSatisfy { p in [nil, .piano, .pad].allSatisfy { k in [ipad, phone].allSatisfy { at(.automatic, k, $0, p).picture == at(.off, nil, $0, p).picture } } })
        check("picture and panel fit, whatever is chosen", Panel.allCases.allSatisfy { w in [ipad, phone, CGSize(width: 420, height: 320)].allSatisfy { a in [text, vga, game].allSatisfy { let r = at(w, nil, a, $0); return r.height + r.picture.height <= a.height + 0.01 && r.picture.width <= a.width && r.picture.height > 0.4 * a.height * 0.99 || $0 == text && r.picture.width == a.width } } })
        check("no two keys of a row are the same", [nil, .piano, .pad].allSatisfy { PanelKey.strip($0).allSatisfy { Set($0).count == $0.count && $0.count <= 12 } })
        check("a gamepad's keys are kept", PanelKey.kept(PanelKey.keep([.esc, .tab, .ctrl, .alt, .space, .enter])) == [.esc, .tab, .ctrl, .alt, .space, .enter] && PanelKey.kept("1,2") == PanelKey.buttons && PanelKey.kept(nil) == PanelKey.buttons)
        check("letters have their codes", PanelKey.letters.count == 26 && PanelKey.letters.first { $0.name == "Y" }?.code == 0x15 && PanelKey.letters.first { $0.name == "M" }?.code == 0x32 && Set(PanelKey.choices.map(\.code)).count == PanelKey.choices.count)
        let r: CGFloat = 60
        check("the cross: eight ways and a middle", PanelKey.arrows(50, 0, radius: r) == [0xE04D] && PanelKey.arrows(-40, 40, radius: r) == [0xE04B, 0xE050] && PanelKey.arrows(0, -50, radius: r) == [0xE048] && PanelKey.arrows(-50, -1, radius: r) == [0xE04B] && PanelKey.arrows(35, -35, radius: r) == [0xE04D, 0xE048] && PanelKey.arrows(3, 3, radius: r).isEmpty)
        let k = PianoKeys(size: CGSize(width: 840, height: 200), first: 48)
        check("the piano: 21 white keys of three octaves", k.whites == 21 && k.note(at: CGPoint(x: 5, y: 190)) == 48 && k.note(at: CGPoint(x: 835, y: 190)) == 83 && k.blacks.count == 15)
        check("black keys lie over the white ones", k.note(at: CGPoint(x: 40, y: 20)) == 49 && k.note(at: CGPoint(x: 42, y: 190)) == 50 && k.note(at: CGPoint(x: 120, y: 20)) == 53 || k.note(at: CGPoint(x: 120, y: 20)) == 52)
        check("beside it there is no key, and none above 127", k.note(at: CGPoint(x: -3, y: 50)) == nil && k.note(at: CGPoint(x: 841, y: 50)) == nil && (0..<840).allSatisfy { (PianoKeys(size: k.size, first: 96).note(at: CGPoint(x: $0, y: 190)) ?? 0) <= 127 })
        check("louder nearer to the player; octaves stay in range", k.velocity(at: CGPoint(x: 0, y: 0)) == 40 && k.velocity(at: CGPoint(x: 0, y: 300)) == 120 && PianoKeys.octave(48, by: -9) == 0 && PianoKeys.octave(96, by: 1) == 96)
        exit(failed == 0 ? 0 : 1)
    }
}
