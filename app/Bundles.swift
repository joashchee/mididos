// Installs .mDOS files on C: (docs/MDOS.md). Foundation only, so that tests/install_test.swift runs it on a computer.
import CryptoKit
import Foundation

struct Manifest: Codable {
    struct Program: Codable, Hashable { var name: String, run: String, options: String?, speed: String? }
    var mdos: Int, id: String, name: String, version: String, folder: String, programs: [Program], files: [String: String]
}

struct BundleStore {
    struct Problem: LocalizedError { let errorDescription: String?; init(_ s: String) { errorDescription = s } }
    let c: URL                                              // the folder that is C:
    let records: URL                                        // what is installed, and the bundles themselves
    static let mostFiles = 5000, mostBytes = 512 << 20
    private var files: FileManager { .default }

    func prepare() throws { for f in [c, records] { try files.createDirectory(at: f, withIntermediateDirectories: true) } }
    func installed() -> [Manifest] {
        ((try? files.contentsOfDirectory(at: records, includingPropertiesForKeys: nil)) ?? []).filter { $0.pathExtension == "json" }
            .compactMap { (try? Data(contentsOf: $0)).flatMap { try? JSONDecoder().decode(Manifest.self, from: $0) } }.sorted { $0.name.lowercased() < $1.name.lowercased() }
    }

    // ---- names
    static func good(_ part: String) -> Bool {              // one 8.3 name
        let p = part.split(separator: ".", omittingEmptySubsequences: false)
        guard (1...2).contains(p.count), (1...8).contains(p[0].count), p.count == 1 || (1...3).contains(p[1].count) else { return false }
        let allowed = Set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-~!#$%&'()@^{}")
        guard p.allSatisfy({ $0.allSatisfy(allowed.contains) }) else { return false }
        let devices: Set<String> = Set(["CON", "PRN", "AUX", "NUL", "CLOCK$"] + (1...9).flatMap { ["COM\($0)", "LPT\($0)"] })
        return !devices.contains(String(p[0]))
    }
    static func goodPath(_ path: String) -> Bool {
        let parts = path.split(separator: "/", omittingEmptySubsequences: false).map(String.init)
        return (1...8).contains(parts.count) && path.count <= 60 && parts.allSatisfy(good)
    }
    /// -1, 0 or 1; nil when one is not numbers and dots.
    static func compare(_ a: String, _ b: String) -> Int? {
        func numbers(_ s: String) -> [Int]? {
            let p = s.split(separator: ".", omittingEmptySubsequences: false); guard (1...4).contains(p.count) else { return nil }
            let n = p.compactMap { $0.count <= 6 && $0.allSatisfy { $0.isASCII && $0.isNumber } ? Int($0) : nil }; return n.count == p.count ? n : nil
        }
        guard var x = numbers(a), var y = numbers(b) else { return nil }
        while x.count < 4 { x.append(0) }; while y.count < 4 { y.append(0) }
        for (i, j) in zip(x, y) where i != j { return i < j ? -1 : 1 }
        return 0
    }
    static func hash(_ d: Data) -> String { SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined() }

    // ---- reading a bundle: every check, nothing written
    static func open(_ data: Data) throws -> (Manifest, ZipReader, [String: ZipReader.Entry]) {
        let zip: ZipReader
        do { zip = try ZipReader(data, most: mostFiles + 200, bytes: mostBytes) } catch { throw Problem(error.localizedDescription) }
        guard let first = zip.entries.first(where: { $0.name == "MDOS.JSON" }), first.size < 4 << 20 else { throw Problem("This is not a .mDOS file.") }
        guard let m = try? JSONDecoder().decode(Manifest.self, from: zip.read(first)) else { throw Problem("Its description cannot be read.") }
        guard m.mdos == 1 else { throw Problem("It needs a newer MIDIDOS.") }
        let letters = Set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")
        guard (3...100).contains(m.id.count), m.id.allSatisfy(letters.contains), !m.id.hasPrefix("."), !m.id.contains("..") else { throw Problem("Its identifier is not allowed.") }
        guard !m.name.isEmpty, m.name.count <= 60, compare(m.version, m.version) != nil else { throw Problem("Its name or version is not allowed.") }
        guard good(m.folder), !m.folder.contains(".") else { throw Problem("Its folder's name is not allowed.") }
        guard !m.files.isEmpty, m.files.count <= mostFiles, m.files.keys.allSatisfy(goodPath) else { throw Problem("It has a file whose name is not allowed.") }
        guard !m.programs.isEmpty, m.programs.count <= 50 else { throw Problem("It names no program.") }
        for p in m.programs {
            guard m.files[p.run] != nil, p.run.hasSuffix(".EXE") || p.run.hasSuffix(".COM"), !p.name.isEmpty, p.name.count <= 60 else { throw Problem("It names a program that is not in it.") }
            guard (p.options ?? "").count <= 120, (p.options ?? "").allSatisfy({ $0.isASCII && $0 >= " " }) else { throw Problem("A program's options are not allowed.") }
        }
        var found: [String: ZipReader.Entry] = [:]
        for e in zip.entries where e.name != "MDOS.JSON" {
            if e.name.hasSuffix("/") { continue }           // a folder's own entry says nothing
            guard e.name.hasPrefix("FILES/"), found.updateValue(e, forKey: String(e.name.dropFirst(6))) == nil else { throw Problem("It holds something it does not list.") }
        }
        guard Set(found.keys) == Set(m.files.keys) else { throw Problem("What it holds is not what it lists.") }
        return (m, zip, found)
    }

    // ---- C:
    private func record(_ id: String) -> URL { records.appendingPathComponent(id + ".json") }
    private func left(_ id: String) -> URL { records.appendingPathComponent(id + ".left") }
    func kept(_ id: String) -> URL { records.appendingPathComponent(id + ".mDOS") }
    /// Installs or updates. `progress`: 0 to 1.
    @discardableResult func install(_ data: Data, progress: (Double) -> Void = { _ in }) throws -> Manifest {
        try prepare()
        let (m, zip, entries) = try Self.open(data), all = installed(), was = all.first { $0.id.lowercased() == m.id.lowercased() }
        if let was, Self.compare(m.version, was.version) == -1 { throw Problem("\(m.name) \(was.version) is installed, which is newer than \(m.version).") }
        if let other = all.first(where: { $0.folder == m.folder && $0.id.lowercased() != m.id.lowercased() }) { throw Problem("\(other.name) already has the folder \(m.folder) on C:.") }
        if let was, was.folder != m.folder { throw Problem("It wants another folder than the version that is installed. Remove that one first.") }
        let folder = c.appendingPathComponent(m.folder)
        let left = try? String(contentsOf: self.left(m.id), encoding: .utf8)               // its own folder, with what the person made in it
        if was == nil, left != m.folder, files.fileExists(atPath: folder.path) { throw Problem("There is already a folder \(m.folder) on C:, which MIDIDOS did not make.") }
        // unpacked beside C: first, and checked
        let stage = records.appendingPathComponent("stage-" + UUID().uuidString); defer { try? files.removeItem(at: stage) }
        for (n, (path, e)) in entries.sorted(by: { $0.key < $1.key }).enumerated() {
            let d: Data; do { d = try zip.read(e) } catch { throw Problem(error.localizedDescription) }
            guard Self.hash(d) == m.files[path]?.lowercased() else { throw Problem("\(path) is not the file it should be.") }
            let to = stage.appendingPathComponent(path)
            try files.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true); try d.write(to: to)
            progress(Double(n + 1) / Double(entries.count) * 0.9)
        }
        for path in m.files.keys { try clear(folder, path) }        // no link, and nothing of the wrong kind, on the way
        if let was { for (path, hash) in was.files where m.files[path] == nil && Self.goodPath(path) { takeAway(folder, path, unless: hash) } }
        for path in m.files.keys.sorted() {
            let to = folder.appendingPathComponent(path)
            // changed by the person, or by the program for them, and the same in both versions: theirs stays
            if let old = was?.files[path]?.lowercased(), old == m.files[path]?.lowercased(), let d = try? Data(contentsOf: to), Self.hash(d) != old { continue }
            try files.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
            if files.fileExists(atPath: to.path) { try files.removeItem(at: to) }
            try files.moveItem(at: stage.appendingPathComponent(path), to: to)
        }
        try whole(data, kept(m.id))
        try whole(JSONEncoder().encode(m), record(m.id)); try? files.removeItem(at: self.left(m.id))
        progress(1)
        return m
    }
    private func whole(_ d: Data, _ to: URL) throws {       // there whole or not at all
        let part = to.appendingPathExtension("part")
        try d.write(to: part)
        guard rename(part.path, to.path) == 0 else { throw Problem("C: could not be written: \(String(cString: strerror(errno))).") }
    }
    private func clear(_ folder: URL, _ path: String) throws {
        var at = folder; let parts = [""] + path.split(separator: "/").map(String.init)
        for (n, p) in parts.enumerated() {
            if n > 0 { at = at.appendingPathComponent(p) }
            guard let kind = try? files.attributesOfItem(atPath: at.path)[.type] as? FileAttributeType else { return }      // not there yet
            guard kind == (n == parts.count - 1 ? .typeRegular : .typeDirectory) else { throw Problem("Something else is in the way at \(path) on C:.") }
        }
    }
    /// Removes a file that is still as it was installed, and the folders that are then empty.
    private func takeAway(_ folder: URL, _ path: String, unless hash: String) {
        let f = folder.appendingPathComponent(path)
        guard (try? clear(folder, path)) != nil, let d = try? Data(contentsOf: f), Self.hash(d) == hash.lowercased() else { return }
        try? files.removeItem(at: f)
        var up = f.deletingLastPathComponent()
        while up.path.count >= folder.path.count, (try? files.contentsOfDirectory(atPath: up.path))?.isEmpty == true { try? files.removeItem(at: up); up = up.deletingLastPathComponent() }
    }
    /// What it installed goes, unless it was changed since; nothing else on C: and nothing on D:.
    func remove(_ id: String) throws {
        guard let m = installed().first(where: { $0.id == id }) else { return }
        for (path, hash) in m.files where Self.goodPath(path) { takeAway(c.appendingPathComponent(m.folder), path, unless: hash) }
        if files.fileExists(atPath: c.appendingPathComponent(m.folder).path) { try whole(Data(m.folder.utf8), left(m.id)) }
        try files.removeItem(at: record(m.id)); try? files.removeItem(at: kept(m.id))
    }
    /// The bundles that come with the app: put in when they are new here or newer than what is.
    func ship(_ folder: URL) throws {
        for f in ((try? files.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []) where f.pathExtension.lowercased() == "mdos" {
            let d = try Data(contentsOf: f), m = try Self.open(d).0
            if let was = installed().first(where: { $0.id == m.id }), (Self.compare(m.version, was.version) ?? 0) <= 0 { continue }
            if removedByPerson(m) { continue }
            try install(d)
        }
    }
    private var gone: URL { records.appendingPathComponent("removed.txt") }
    func removedByPerson(_ m: Manifest) -> Bool { ((try? String(contentsOf: gone, encoding: .utf8)) ?? "").split(separator: "\n").contains(Substring(m.id)) }
    func noteRemoved(_ id: String) { try? whole(Data((((try? String(contentsOf: gone, encoding: .utf8)) ?? "") + id + "\n").utf8), gone) }
}
