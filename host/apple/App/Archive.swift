// SPDX-License-Identifier: GPL-2.0-or-later
// Unpacking an archive of the DOS days (../Unpack/unpack.h) into a folder of its own on C:. An archive is not trusted: nothing is written
// outside the folder, each file must match its checksum, and the sizes are limited. Foundation only, for tests/test_archives.sh.
import CryptoKit
import Foundation

enum Archive {
    struct Failure: LocalizedError { let errorDescription: String? }
    static let most = 1 << 30          // bytes unpacked, all files together
    static let kinds = ["zip", "lzh", "lha", "arj", "arc", "zoo", "exe"]          // an .exe may unpack itself

    /// Unpacks onto C: and returns the new folder. On failure nothing is left there.
    @discardableResult static func unpack(_ file: URL, onto drives: Drives) throws -> URL {
        let files = try read(file)
        // everything in one folder already: that folder it is, and not a folder in a folder
        let top = files[0].path[0], lift = files.allSatisfy { $0.path.count > 1 && $0.path[0] == top }
        try drives.make()
        let folder = drives.free(for: lift ? top : file.deletingPathExtension().lastPathComponent)
        do { try write(files, lift, into: folder) } catch { try? FileManager.default.removeItem(at: folder); throw error }
        return folder
    }

    /// The programs that come with the app (`from`, in its bundle): each put on C: once, and again when an update brings another. Not when the
    /// person took its folder away; and what else is in the folder stays.
    static func putShipped(from: URL, onto drives: Drives) throws {
        var kept: [String: [String]] = [:]                   // the archive's name: its hash and its folder's name
        if let data = try? Data(contentsOf: drives.shipped) { kept = try PropertyListDecoder().decode([String: [String]].self, from: data) }
        for file in try FileManager.default.contentsOfDirectory(at: from, includingPropertiesForKeys: nil) where file.pathExtension == "zip" {
            let hash = SHA256.hash(data: try Data(contentsOf: file)).map { String(format: "%02x", $0) }.joined(), was = kept[file.lastPathComponent]
            if was?.first == hash { continue }
            if let name = was?.last {
                let folder = drives.c.appendingPathComponent(name, isDirectory: true)
                guard FileManager.default.fileExists(atPath: folder.path) else { continue }
                try write(try read(file), true, into: folder)
                kept[file.lastPathComponent] = [hash, name]
            } else {
                kept[file.lastPathComponent] = [hash, try unpack(file, onto: drives).lastPathComponent]
            }
            try PropertyListEncoder().encode(kept).write(to: drives.shipped)
        }
    }

    private struct Item { let path: [String], stamp: UInt32, data: Data }

    /// All of it, checked, before anything is written.
    private static func read(_ file: URL) throws -> [Item] {
        try Data(contentsOf: file, options: .mappedIfSafe).withUnsafeBytes { raw in
            var why: UnsafePointer<CChar>?
            guard let at = raw.bindMemory(to: UInt8.self).baseAddress else { throw Failure(errorDescription: "The file is empty.") }
            guard let u = unpack_open(at, raw.count, &why) else {
                let run = file.pathExtension.lowercased() == "exe" ? " To run a program, open the folder it is in." : ""
                throw Failure(errorDescription: (why.map { String(cString: $0) } ?? "It cannot be opened.") + run)
            }
            defer { unpack_free(u) }
            let all = (0..<unpack_count(u)).map { unpack_file(u, $0) }
            guard all.reduce(0, { $0 + Int($1.size) }) <= most else { throw Failure(errorDescription: "It unpacks to more than mididos accepts (1 GB).") }
            return try all.enumerated().map { i, f in
                let name = String(cString: f.name), size = Int(f.size)
                guard let room = malloc(max(1, size)) else { throw Failure(errorDescription: "There is not enough memory.") }
                if let bad = unpack_read(u, Int32(i), room.assumingMemoryBound(to: UInt8.self)) {
                    free(room)
                    throw Failure(errorDescription: "\(name): \(String(cString: bad))")
                }
                return Item(path: name.split(separator: "/").map(String.init), stamp: f.stamp, data: Data(bytesNoCopy: room, count: size, deallocator: .free))
            }
        }
    }

    private static func write(_ items: [Item], _ lift: Bool, into folder: URL) throws {
        let files = FileManager.default
        for item in items {
            let to = item.path.dropFirst(lift ? 1 : 0).reduce(folder) { $0.appendingPathComponent($1) }
            try files.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
            try item.data.write(to: to)
            if let date = date(item.stamp) { try? files.setAttributes([.modificationDate: date], ofItemAtPath: to.path) }
        }
    }

    /// DOS's date and time.
    private static func date(_ stamp: UInt32) -> Date? {
        guard stamp >> 16 != 0 else { return nil }
        let n = Int(stamp)
        return Calendar(identifier: .gregorian).date(from: DateComponents(year: 1980 + (n >> 25), month: n >> 21 & 15, day: n >> 16 & 31,
                                                                         hour: n >> 11 & 31, minute: n >> 5 & 63, second: (n & 31) * 2))
    }
}
