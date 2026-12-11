// SPDX-License-Identifier: GPL-2.0-or-later
// libretro's key codes, and what each platform's keys are in them. DOS reads keys by where they are, so a keyboard is taken
// by position (as on a US keyboard) and DOS applies its own layout.
import Foundation

enum Key {
    static let backspace: UInt32 = 8, tab: UInt32 = 9, enter: UInt32 = 13, escape: UInt32 = 27, space: UInt32 = 32
    static let delete: UInt32 = 127
    static let up: UInt32 = 273, down: UInt32 = 274, right: UInt32 = 275, left: UInt32 = 276
    static let insert: UInt32 = 277, home: UInt32 = 278, end: UInt32 = 279, pageUp: UInt32 = 280, pageDown: UInt32 = 281
    static func f(_ n: Int) -> UInt32 { UInt32(281 + n) }
    static let capsLock: UInt32 = 301, rightShift: UInt32 = 303, shift: UInt32 = 304
    static let rightControl: UInt32 = 305, control: UInt32 = 306, rightAlt: UInt32 = 307, alt: UInt32 = 308

    static func character(_ c: Character) -> UInt32 { UInt32(c.asciiValue ?? 0) }

    /// The key that types a character, and whether Shift is held for it, on a US keyboard.
    static func typing(_ c: Character) -> (key: UInt32, shifted: Bool)? {
        if c == "\n" { return (enter, false) }
        if c == "\t" { return (tab, false) }
        let plain = #"abcdefghijklmnopqrstuvwxyz0123456789-=[]\;',./` "#
        if plain.contains(c) { return (character(c), false) }
        if c.isASCII && c.isUppercase { return (character(Character(c.lowercased())), true) }
        let shifted: [Character: Character] = [
            "!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7", "*": "8", "(": "9", ")": "0",
            "_": "-", "+": "=", "{": "[", "}": "]", "|": "\\", ":": ";", "\"": "'", "<": ",", ">": ".", "?": "/", "~": "`",
        ]
        return shifted[c].map { (character($0), true) }
    }

    #if os(macOS)
    /// macOS virtual key codes.
    static let mac: [UInt16: UInt32] = {
        var map: [UInt16: UInt32] = [:]
        let typed: [(UInt16, Character)] = [
            (0, "a"), (11, "b"), (8, "c"), (2, "d"), (14, "e"), (3, "f"), (5, "g"), (4, "h"), (34, "i"), (38, "j"), (40, "k"),
            (37, "l"), (46, "m"), (45, "n"), (31, "o"), (35, "p"), (12, "q"), (15, "r"), (1, "s"), (17, "t"), (32, "u"),
            (9, "v"), (13, "w"), (7, "x"), (16, "y"), (6, "z"),
            (29, "0"), (18, "1"), (19, "2"), (20, "3"), (21, "4"), (23, "5"), (22, "6"), (26, "7"), (28, "8"), (25, "9"),
            (27, "-"), (24, "="), (33, "["), (30, "]"), (42, "\\"), (41, ";"), (39, "'"), (43, ","), (47, "."), (44, "/"),
            (50, "`"), (49, " "),
        ]
        for (code, c) in typed { map[code] = character(c) }
        let others: [UInt16: UInt32] = [
            36: enter, 48: tab, 51: backspace, 53: escape, 117: delete, 114: insert,
            126: up, 125: down, 124: right, 123: left, 115: home, 119: end, 116: pageUp, 121: pageDown,
            122: f(1), 120: f(2), 99: f(3), 118: f(4), 96: f(5), 97: f(6), 98: f(7), 100: f(8), 101: f(9), 109: f(10),
            103: f(11), 111: f(12),
            // the number pad
            82: 256, 83: 257, 84: 258, 85: 259, 86: 260, 87: 261, 88: 262, 89: 263, 91: 264, 92: 265,
            65: 266, 75: 267, 67: 268, 78: 269, 69: 270, 76: 271,
            56: shift, 60: rightShift, 59: control, 62: rightControl, 58: alt, 61: rightAlt, 57: capsLock,
        ]
        map.merge(others) { a, _ in a }
        return map
    }()
    #else
    /// A hardware keyboard on iPad or iPhone: USB HID usage numbers.
    static func hid(_ usage: Int) -> UInt32? {
        switch usage {
        case 4...29: return 97 + UInt32(usage - 4)                     // a to z
        case 30...38: return 49 + UInt32(usage - 30)                   // 1 to 9
        case 39: return 48
        case 58...69: return f(usage - 57)
        default:
            let others: [Int: UInt32] = [
                40: enter, 41: escape, 42: backspace, 43: tab, 44: space, 45: character("-"), 46: character("="),
                47: character("["), 48: character("]"), 49: character("\\"), 51: character(";"), 52: character("'"),
                53: character("`"), 54: character(","), 55: character("."), 56: character("/"), 57: capsLock,
                73: insert, 74: home, 75: pageUp, 76: delete, 77: end, 78: pageDown, 79: right, 80: left, 81: down, 82: up,
                224: control, 225: shift, 226: alt, 228: rightControl, 229: rightShift, 230: rightAlt,
            ]
            return others[usage]
        }
    }
    #endif
}
