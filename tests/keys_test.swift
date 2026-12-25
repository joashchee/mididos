// A connected keyboard's keys, and the sound's breaks, as the app has them.
@main struct Tests {
    static func main() {
        var failed = 0
        func check(_ what: String, _ ok: Bool) { print((ok ? "PASS " : "FAIL ") + what); if !ok { failed += 1 } }
        // the PC's rows, from the scan code of their first key; USB counts letters by the alphabet
        for (row, first) in [("qwertyuiop", 0x10), ("asdfghjkl", 0x1E), ("zxcvbnm", 0x2C)] {
            check(row, row.utf8.enumerated().allSatisfy { HardKeys.code(Int($1) - 97 + 4) == Int32(first + $0) })
        }
        check("1 to 0", (0..<10).allSatisfy { HardKeys.code(0x1E + $0) == Int32(2 + $0) })
        check("F1 to F12", (0..<12).map { HardKeys.code(0x3A + $0) } == (0x3B...0x44).map { Int32($0) } + [0x57, 0x58])
        check("arrows: right, left, down, up", (0x4F...0x52).map { HardKeys.code($0) } == [0xE04D, 0xE04B, 0xE050, 0xE048])
        check("the number pad, 1 to 9, 0 and the point", (0x59...0x63).map { HardKeys.code($0) } == [0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49, 0x52, 0x53])
        check("left and right Ctrl, Shift, Alt", [0xE0, 0xE1, 0xE2, 0xE4, 0xE5, 0xE6].map { HardKeys.code($0) } == [0x1D, 0x2A, 0x38, 0xE01D, 0x36, 0xE038])
        let all = (0...0xFF).filter { $0 != 0x32 }.compactMap { HardKeys.code($0) }          // 0x32 is 0x31 on other keyboards
        check("no code twice", Set(all).count == all.count)
        check("Command and what a PC has not stay with the system", HardKeys.command.allSatisfy { HardKeys.code($0) == nil } && HardKeys.code(0) == nil && HardKeys.code(0x68) == nil && HardKeys.code(-1) == nil)
        check("letters and arrows repeat; Shift and the locks do not", HardKeys.repeats(0x04) && HardKeys.repeats(0x52) && ![0xE1, 0x39, 0x53, 0x47].contains(where: HardKeys.repeats))

        var b = SoundBreak(); b.began()
        check("during a call: waits, however often", (0..<20).allSatisfy { _ in b.failed(front: true) == .wait } && b.held)
        b.ended()
        check("after it, at the back: waits", (0..<20).allSatisfy { _ in b.failed(front: false) == .wait } && !b.held)
        check("after it, in front: again, and in the end says so", (1..<SoundBreak.most).allSatisfy { _ in b.failed(front: true) == .again } && b.failed(front: true) == .tell)
        _ = b.failed(front: true); b.ended()
        check("a new break has all its tries", (1..<SoundBreak.most).allSatisfy { _ in b.failed(front: true) == .again })
        if failed > 0 { fatalError("\(failed) failed") }
    }
}
