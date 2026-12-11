// SPDX-License-Identifier: GPL-2.0-or-later
// Unpacking a zip of a DOS program into a folder. Only what such zips use: stored and deflated files, no encryption, no
// zip64. The zip is not trusted: nothing is written outside the folder, and its sizes are limited.
import Compression
import Foundation

enum Zip {
    struct Failure: LocalizedError, Equatable {
        let errorDescription: String?
        static let damaged = Failure(errorDescription: "The zip file is damaged.")
        static let unsupported = Failure(errorDescription: "The zip file uses a feature mididos cannot read, such as a password.")
        static let tooBig = Failure(errorDescription: "The zip file unpacks to more than mididos accepts (1 GB).")
        static let unsafe = Failure(errorDescription: "The zip file names a place outside its own folder, so it was not unpacked.")
    }

    static let most = 1 << 30          // bytes unpacked, all files together
    static let mostFiles = 20_000

    private struct Entry {
        let parts: [String]
        let directory: Bool
        let method: Int
        let packed: Int
        let size: Int
        let header: Int
    }

    /// Unpacks `zip` into `folder`, which must not exist yet. On failure nothing is left there.
    static func unpack(_ zip: URL, into folder: URL) throws {
        let data = try Data(contentsOf: zip, options: .mappedIfSafe)
        let entries = try list(data)
        let files = FileManager.default
        try files.createDirectory(at: folder, withIntermediateDirectories: false)
        do {
            for entry in entries {
                let to = entry.parts.reduce(folder) { $0.appendingPathComponent($1) }
                if entry.directory {
                    try files.createDirectory(at: to, withIntermediateDirectories: true)
                } else {
                    try files.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
                    try contents(entry, data).write(to: to)
                }
            }
        } catch {
            try? files.removeItem(at: folder)
            throw error
        }
    }

    private static func number(_ data: Data, _ at: Int, _ bytes: Int) throws -> Int {
        guard at >= 0, at + bytes <= data.count else { throw Failure.damaged }
        var value = 0
        for i in (0..<bytes).reversed() { value = value << 8 | Int(data[data.startIndex + at + i]) }
        return value
    }

    /// The central directory, checked in full before anything is written.
    private static func list(_ data: Data) throws -> [Entry] {
        // the end record is last, followed only by a comment of at most 65535 bytes
        var end = data.count - 22
        while end >= 0 && end >= data.count - 22 - 65535 {
            if try number(data, end, 4) == 0x0605_4b50 { break }
            end -= 1
        }
        guard end >= 0, try number(data, end, 4) == 0x0605_4b50 else { throw Failure.damaged }
        let count = try number(data, end + 10, 2)
        var at = try number(data, end + 16, 4)
        guard count != 0xFFFF, at != 0xFFFF_FFFF else { throw Failure.unsupported }
        guard count <= mostFiles else { throw Failure.tooBig }
        var entries: [Entry] = []
        var total = 0
        for _ in 0..<count {
            guard try number(data, at, 4) == 0x0201_4b50 else { throw Failure.damaged }
            let flags = try number(data, at + 8, 2)
            let method = try number(data, at + 10, 2)
            let packed = try number(data, at + 20, 4)
            let size = try number(data, at + 24, 4)
            let nameLength = try number(data, at + 28, 2)
            let skip = try number(data, at + 30, 2) + number(data, at + 32, 2)
            let unixMode = try number(data, at + 38, 4) >> 16
            let header = try number(data, at + 42, 4)
            guard at + 46 + nameLength <= data.count else { throw Failure.damaged }
            let raw = data[(data.startIndex + at + 46)..<(data.startIndex + at + 46 + nameLength)]
            // old DOS zips name files in code page 437; plain ASCII reads the same either way
            guard let name = String(data: raw, encoding: .utf8) ?? String(data: raw, encoding: .isoLatin1) else { throw Failure.damaged }
            at += 46 + nameLength + skip

            guard flags & 1 == 0, method == 0 || method == 8 else { throw Failure.unsupported }
            guard unixMode & 0o170000 != 0o120000 else { throw Failure.unsafe }          // a link could point anywhere
            let path = name.replacingOccurrences(of: "\\", with: "/")
            let parts = path.split(separator: "/").map(String.init)
            guard !path.hasPrefix("/"), !parts.contains(".."), !parts.contains("."), !path.contains("\0") else { throw Failure.unsafe }
            if parts.isEmpty { continue }
            total += size
            guard total <= most else { throw Failure.tooBig }
            entries.append(Entry(parts: parts, directory: path.hasSuffix("/"), method: method, packed: packed, size: size, header: header))
        }
        return entries
    }

    private static func contents(_ entry: Entry, _ data: Data) throws -> Data {
        guard try number(data, entry.header, 4) == 0x0403_4b50 else { throw Failure.damaged }
        let start = try entry.header + 30 + number(data, entry.header + 26, 2) + number(data, entry.header + 28, 2)
        guard start + entry.packed <= data.count else { throw Failure.damaged }
        let packed = data.subdata(in: (data.startIndex + start)..<(data.startIndex + start + entry.packed))
        if entry.method == 0 {
            guard packed.count == entry.size else { throw Failure.damaged }
            return packed
        }
        if entry.size == 0 { return Data() }
        guard !packed.isEmpty else { throw Failure.damaged }
        // one byte of room to spare shows a file that unpacks to more than it said
        var out = Data(count: entry.size + 1)
        let made = out.withUnsafeMutableBytes { to in
            packed.withUnsafeBytes { from in
                compression_decode_buffer(to.bindMemory(to: UInt8.self).baseAddress!, entry.size + 1,
                                          from.bindMemory(to: UInt8.self).baseAddress!, packed.count, nil, COMPRESSION_ZLIB)
            }
        }
        guard made == entry.size else { throw Failure.damaged }
        return out.prefix(made)
    }
}
