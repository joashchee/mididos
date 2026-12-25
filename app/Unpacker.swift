// Unpacks an archive of the DOS days (engine/unpack.h) into a folder of its own on C: and finds the programs in it. Every archive is treated alike.
// Foundation only, so that tests/install_test.swift runs it on a computer.
import Foundation

struct Unpacker {
    struct Problem: LocalizedError { let errorDescription: String?; init(_ s: String) { errorDescription = s } }
    enum Taken { case ask, replace, beside }                // when C: has a folder of that name
    /// C: has this folder already, and nothing was written.
    struct Exists: Error { let folder: String }
    struct Unpacked { let folder: String, files: Int, programs: [String], best: String?, known: Known.Match? }     // programs: below the folder, with /; best: the one to start
    let c: URL                                              // the folder that is C:
    let work: URL                                           // unpacked here first, and checked; on the same volume
    var known: [Known] = []                                 // the look-up list
    static let mostBytes = 512 << 20
    private var files: FileManager { .default }

    /// Is it an archive that is also a program? Such a one can be run or unpacked.
    static func unpacksItself(_ d: Data) -> Bool {
        d.withUnsafeBytes { p in
            guard let at = p.bindMemory(to: UInt8.self).baseAddress, let u = unpack_open(at, p.count, nil) else { return false }
            defer { unpack_free(u) }; return unpack_runs(u)
        }
    }
    /// One name as DOS has it, 8 and 3.
    static func good(_ part: String) -> Bool {
        let p = part.split(separator: ".", omittingEmptySubsequences: false)
        guard (1...2).contains(p.count), (1...8).contains(p[0].count), p.count == 1 || (1...3).contains(p[1].count) else { return false }
        return p.allSatisfy { $0.allSatisfy(letters.contains) }
    }
    private static let letters = Set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-~!#$%&'()@^{}")
    private static let devices = Set(["CON", "PRN", "AUX", "NUL", "CLOCK$"] + (1...9).flatMap { ["COM\($0)", "LPT\($0)"] })
    /// The folder for an archive of this name: 8 letters at most.
    static func folder(for name: String) -> String {
        let stem = name.contains(".") ? name.split(separator: ".").dropLast().joined(separator: "_") : name
        let s = String(stem.uppercased().replacingOccurrences(of: " ", with: "_").filter(letters.contains).prefix(8))
        return s.isEmpty || devices.contains(s) ? "PROGRAM" : s
    }

    func unpack(_ data: Data, name: String, taken: Taken = .ask, progress: (Double) -> Void = { _ in }) throws -> Unpacked {
        try data.withUnsafeBytes { raw in
            var why: UnsafePointer<CChar>?
            guard let at = raw.bindMemory(to: UInt8.self).baseAddress else { throw Problem("The file is empty.") }
            guard let u = unpack_open(at, raw.count, &why) else { throw Problem(why.map { String(cString: $0) } ?? "It cannot be opened.") }
            defer { unpack_free(u) }
            let all = (0..<unpack_count(u)).map { i -> (path: [String], file: UnpackFile) in
                let f = unpack_file(u, i)
                return (String(cString: f.name).split(separator: "/").map { let s = String($0), big = s.uppercased(); return Self.good(big) ? big : s }, f)
            }
            guard all.reduce(0, { $0 + Int($1.file.size) }) <= Self.mostBytes else { throw Problem("It is too large.") }
            guard all.allSatisfy({ $0.path.count <= 16 && !$0.path.contains { Self.devices.contains(String($0.uppercased().split(separator: ".").first ?? "")) } }) else { throw Problem("It holds a file whose name is not allowed.") }
            // everything in one folder already: that folder it is, and not a folder in a folder
            let top = all[0].path[0], lift = all.allSatisfy { $0.path.count > 1 && $0.path[0] == top }
            var folder = Self.folder(for: lift && Self.good(top) ? top.replacingOccurrences(of: ".", with: "_") : name)
            try files.createDirectory(at: c, withIntermediateDirectories: true)
            if there(folder) {
                switch taken {
                case .ask: throw Exists(folder: folder)
                case .replace: break
                case .beside: folder = (2...999).lazy.map { n in String(folder.prefix(8 - "\(n)".count)) + "\(n)" }.first { !there($0) } ?? folder
                    if there(folder) { throw Problem("C: has too many folders of that name.") }
                }
            }
            let stage = work.appendingPathComponent("stage-" + UUID().uuidString); defer { try? files.removeItem(at: stage) }
            try files.createDirectory(at: stage, withIntermediateDirectories: true)
            var made: [String] = [], known = Set<String>(), sum = 0; let total = max(1, all.reduce(0) { $0 + Int($1.file.size) })
            for (i, one) in all.enumerated() {
                let path = one.path.dropFirst(lift ? 1 : 0).joined(separator: "/"), size = Int(one.file.size), to = stage.appendingPathComponent(path)
                guard let room = malloc(max(1, size)) else { throw Problem("There is not enough memory.") }
                if let bad = unpack_read(u, Int32(i), room.assumingMemoryBound(to: UInt8.self)) { free(room); throw Problem("\(path): \(String(cString: bad))") }
                let d = Data(bytesNoCopy: room, count: size, deallocator: .free)              // only now: a small one is copied at once
                try files.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true); try d.write(to: to)
                if let t = Self.time(one.file.stamp) { try? files.setAttributes([.modificationDate: t], ofItemAtPath: to.path) }
                if known.insert(path).inserted { made.append(path) }
                sum += size; progress(Double(sum) / Double(total) * 0.95)
            }
            let home = c.appendingPathComponent(folder)
            if there(folder) {                              // file by file: what else is in it stays
                for path in made { try clear(home, path) }
                for path in made {
                    let to = home.appendingPathComponent(path)
                    try files.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
                    guard rename(stage.appendingPathComponent(path).path, to.path) == 0 else { throw Problem("C: could not be written: \(String(cString: strerror(errno))).") }
                }
            } else { try files.moveItem(at: stage, to: home) }
            progress(1)
            return look(folder, made, hint: (name as NSString).deletingPathExtension)
        }
    }
    /// The programs among a folder's files on C:, and which to start: a known one's, else the guess.
    private func look(_ folder: String, _ made: [String], hint: String) -> Unpacked {
        let home = c.appendingPathComponent(folder), k = Known.find(known, in: made)
        let programs = made.filter { Guess.kinds.contains(($0 as NSString).pathExtension.lowercased()) }.sorted { ($0.filter { $0 == "/" }.count, $0) < ($1.filter { $0 == "/" }.count, $1) }
        return Unpacked(folder: folder, files: made.count, programs: programs, best: k?.program ?? Guess.order(programs, in: home, hints: [folder, hint]).first, known: k)
    }
    /// A folder that is on C: already.
    func look(_ folder: String) -> Unpacked { look(folder, inside(folder), hint: folder) }
    private func inside(_ folder: String) -> [String] {
        guard let all = files.enumerator(atPath: c.appendingPathComponent(folder).path) else { return [] }
        var out: [String] = []
        while let f = all.nextObject() as? String { if all.fileAttributes?[.type] as? FileAttributeType == .typeRegular { out.append(f) } }
        return out
    }
    /// The folders at the top of C:, each with its programs: to see afterwards what an installer brought.
    func folders() -> [String: Set<String>] {
        var all: [String: Set<String>] = [:]
        for f in (try? files.contentsOfDirectory(at: c, includingPropertiesForKeys: [.isDirectoryKey])) ?? [] where (try? f.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true {
            all[f.lastPathComponent] = Set(inside(f.lastPathComponent).filter { Guess.kinds.contains(($0 as NSString).pathExtension.lowercased()) })
        }
        return all
    }
    /// New folders with programs in them; `home`: the installer's own folder, when it was one that ran: programs that are new there count too.
    static func brought(_ before: [String: Set<String>], _ after: [String: Set<String>], home: String?) -> [String] {
        after.filter { f, now in !now.isEmpty && (before[f].map { f.uppercased() == home?.uppercased() && !now.subtracting($0).isEmpty } ?? true) }.keys.sorted()
    }
    private func there(_ folder: String) -> Bool { (try? files.contentsOfDirectory(atPath: c.path))?.contains { $0.uppercased() == folder } ?? false }
    /// No link and nothing of the wrong kind on the way to a file that is to be replaced.
    private func clear(_ folder: URL, _ path: String) throws {
        var at = folder; let parts = [""] + path.split(separator: "/").map(String.init)
        for (n, p) in parts.enumerated() {
            if n > 0 { at = at.appendingPathComponent(p) }
            guard let kind = try? files.attributesOfItem(atPath: at.path)[.type] as? FileAttributeType else { return }      // not there yet
            guard kind == (n == parts.count - 1 ? .typeRegular : .typeDirectory) else { throw Problem("Something else is in the way at \(path) on C:.") }
        }
    }
    private static func time(_ t: UInt32) -> Date? {
        guard t >> 16 != 0 else { return nil }
        let n = Int(t); return Calendar(identifier: .gregorian).date(from: DateComponents(year: 1980 + (n >> 25), month: n >> 21 & 15, day: n >> 16 & 31, hour: n >> 11 & 31, minute: n >> 5 & 63, second: (n & 31) * 2))
    }
}
