// SPDX-License-Identifier: GPL-2.0-or-later
// The app's own two drives: C: for programs and D: for what is made with them. Foundation only, for tests/test_drives.sh.
import Foundation

struct Drives {
    let c, d: URL
    /// Which of the programs that come with the app were put on C:, as which version (Archive.putShipped).
    let shipped: URL

    /// In Files on iPad and iPhone. On a Mac in Application Support, which needs no permission, in the App Store's sandbox too.
    static var own: Drives {
        let files = FileManager.default
        #if os(macOS)
        return Drives(in: files.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("mididos", isDirectory: true))
        #else
        return Drives(in: files.urls(for: .documentDirectory, in: .userDomainMask)[0])
        #endif
    }

    init(in home: URL) {
        shipped = home.appendingPathComponent("shipped.plist")
        c = home.appendingPathComponent("DOSBOOT", isDirectory: true)
        d = home.appendingPathComponent("DOSDATA", isDirectory: true)
    }

    func make() throws {
        for drive in [c, d] { try FileManager.default.createDirectory(at: drive, withIntermediateDirectories: true) }
    }

    /// A folder on C: that does not exist yet, for an archive of this name: one DOS can type, at most eight letters and digits.
    func free(for name: String) -> URL {
        let plain = name.applyingTransform(.stripDiacritics, reverse: false) ?? name
        let good = plain.uppercased().unicodeScalars.filter { ("A"..."Z").contains($0) || ("0"..."9").contains($0) || $0 == "_" || $0 == "-" }
        var short = String(String.UnicodeScalarView(good.prefix(8)))
        // what DOS keeps for its devices cannot be a folder
        let device = ["CON", "PRN", "AUX", "NUL", "CLOCK"].contains(short) || (short.count == 4 && (short.hasPrefix("COM") || short.hasPrefix("LPT")) && short.last!.isNumber)
        if short.isEmpty || device { short = "PROGRAM" }
        var folder = c.appendingPathComponent(short, isDirectory: true), n = 2
        while FileManager.default.fileExists(atPath: folder.path) {
            folder = c.appendingPathComponent(short.prefix(8 - String(n).count) + String(n), isDirectory: true)
            n += 1
        }
        return folder
    }
}
