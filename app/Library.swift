// What can be run: the programs the person added, most of them unpacked onto C: here.
import CryptoKit
import SwiftUI
import UniformTypeIdentifiers

struct Program: Identifiable, Hashable {
    let title: String                                   // shown: the person's name for it, or the file's
    var plain = ""                                      // the file's, without folder and extension
    let path: String                                    // in DOS: C:\\PLAYER\\PLAY.EXE
    let drive: String                                   // the host's folder that is C:
    let folder: String                                  // and the one the program is in
    var id: String { drive + path }
    var name: String { String(path.split(separator: "\\").last ?? "") }
    /// Its options are kept under this.
    var key: String { path.filter({ $0 == "\\" }).count == 1 ? name : path }
    var others: [DosFile] { DosFile.list(folder).filter { !$0.isProgram && !$0.isFolder } }
}

struct Taken { let url: URL, folder: String }
struct Found: Identifiable { let unpacked: Unpacker.Unpacked; var id: String { unpacked.folder } }

@MainActor final class Library: ObservableObject {
    @Published private(set) var added: [Program] = []
    /// A program outside the drives, whose folder is still to be allowed.
    @Published var asking: URL?
    /// An archive that is a program too: to be unpacked, or run.
    @Published var either: URL?
    /// An archive whose folder C: has already.
    @Published var taken: Taken?
    /// What was unpacked, with its programs to choose from.
    @Published var found: Found?
    @Published private(set) var working: Double?               // the unpacking's progress
    @Published var problem: String?
    @Published var done: String?
    private var kept: [AddedProgram] = [] { didSet { UserDefaults.standard.set(try? JSONEncoder().encode(kept), forKey: "added") } }
    private var folders: [Data: URL] = [:]                     // the outside folders that are open

    nonisolated static let documents = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    nonisolated static let c = documents.appendingPathComponent("DOSBOOT"), d = documents.appendingPathComponent("DOSDATA")
    nonisolated static let unpacker = Unpacker(c: c, work: FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Unpacking"))

    init() {
        do { for f in [Self.c, Self.d] { try FileManager.default.createDirectory(at: f, withIntermediateDirectories: true) } } catch { problem = "The drives could not be made: \(error.localizedDescription)" }
        if let d = UserDefaults.standard.data(forKey: "added") { kept = (try? JSONDecoder().decode([AddedProgram].self, from: d)) ?? [] }
        refresh()
        try? FileManager.default.removeItem(at: Self.unpacker.work)               // what an ended app left half done
        ship()
    }
    func refresh() {
        added = kept.compactMap { a in
            guard let root = root(of: a) else { return nil }
            let inside = a.path.dropFirst(3).split(separator: "\\").dropLast().joined(separator: "/")
            let folder = inside.isEmpty ? root.path : Self.host(root, String(inside)), last = a.path.split(separator: "\\").last.map(String.init)
            let file = DosFile.list(folder).first { $0.dos == last }?.host
            return Program(title: a.title(file: file), plain: AddedProgram(path: a.path, bookmark: nil).title(file: file), path: a.path, drive: root.path, folder: folder)
        }
    }
    private func root(of a: AddedProgram) -> URL? {
        guard let b = a.bookmark else { return Self.c }
        if let u = folders[b] { return u }
        var stale = false
        guard let u = try? URL(resolvingBookmarkData: b, bookmarkDataIsStale: &stale), u.startAccessingSecurityScopedResource() else { return nil }
        folders[b] = u; return u
    }
    /// The host's folder for a DOS one, name by name.
    private static func host(_ root: URL, _ dos: String) -> String {
        dos.split(separator: "/").reduce(root.path) { at, part in at + "/" + (DosFile.list(at).first { $0.isFolder && $0.dos == part }?.host ?? String(part)) }
    }
    /// The DOS path of a file below a folder; nil when it is not there.
    private static func dos(_ file: URL, below root: URL) -> String? {
        let a = root.standardizedFileURL.resolvingSymlinksInPath().pathComponents, b = file.standardizedFileURL.resolvingSymlinksInPath().pathComponents
        guard b.count > a.count, Array(b.prefix(a.count)) == a else { return nil }
        var at = root.path, out = "C:"
        for part in b.dropFirst(a.count) { guard let f = DosFile.list(at).first(where: { $0.host == part }) else { return nil }; out += "\\" + f.dos; at += "/" + part }
        return out
    }
    /// The person's own name for a program; an empty one gives the file's back.
    func rename(_ p: Program, to typed: String) {
        guard let i = kept.firstIndex(where: { $0.path == p.path && root(of: $0)?.path == p.drive }), kept[i].name != AddedProgram.tidy(typed) else { return }
        kept[i].name = AddedProgram.tidy(typed); refresh()
    }
    func forget(_ p: Program) { kept.removeAll { $0.path == p.path && root(of: $0)?.path == p.drive }; refresh() }
    private func add(_ a: AddedProgram) { if !kept.contains(where: a.sameProgram) { kept.append(a) }; refresh() }
    /// The folder the person allowed for `asking`.
    func allow(_ folder: URL) {
        guard let file = asking else { return }
        asking = nil
        guard folder.startAccessingSecurityScopedResource() else { problem = "This folder cannot be opened."; return }
        guard let path = Self.dos(file, below: folder), let b = try? folder.bookmarkData() else { folder.stopAccessingSecurityScopedResource(); problem = "\(file.lastPathComponent) is not in that folder."; return }
        folders[b] = folder
        add(AddedProgram(path: path, bookmark: b))
    }
    /// A file from the browser, or one opened with the app: a program, or an archive.
    func open(_ url: URL) {
        let kind = url.pathExtension.lowercased()
        if kind == "bat" { program(url); return }
        guard ["exe", "com"].contains(kind) else { unpack(url); return }
        DispatchQueue.global(qos: .userInitiated).async {
            let both = (try? Self.read(url)).map(Unpacker.unpacksItself) ?? false
            DispatchQueue.main.async { if both { self.either = url } else { self.program(url) } }
        }
    }
    func program(_ url: URL) {
        if let path = Self.dos(url, below: Self.c) { add(AddedProgram(path: path, bookmark: nil)) } else { asking = url }
    }
    var prompt: Program { Program(title: "DOS prompt", path: "C:\\COMMAND.COM", drive: Self.c.path, folder: Self.c.path) }
    nonisolated private static func read(_ url: URL) throws -> Data {
        let scoped = url.startAccessingSecurityScopedResource(); defer { if scoped { url.stopAccessingSecurityScopedResource() } }
        guard (try url.resourceValues(forKeys: [.fileSizeKey]).fileSize ?? 0) < Unpacker.mostBytes else { throw Unpacker.Problem("It is too large.") }
        return try Data(contentsOf: url)
    }
    func unpack(_ url: URL, _ how: Unpacker.Taken = .ask) {
        work { [weak self] in
            do {
                let u = try Self.unpacker.unpack(Self.read(url), name: url.lastPathComponent, taken: how) { p in DispatchQueue.main.async { if self?.working != nil { self?.working = p } } }
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { if u.programs.isEmpty { self?.done = "It is unpacked to C:\\\(u.folder). There is no .EXE or .COM in it." } else { self?.found = Found(unpacked: u) } }
            } catch let e as Unpacker.Exists { DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { self?.taken = Taken(url: url, folder: e.folder) } }
        }
    }
    /// The programs ticked, put in the list.
    func list(_ programs: Set<String>, of u: Unpacker.Unpacked) {
        let home = Self.c.appendingPathComponent(u.folder)
        for p in u.programs where programs.contains(p) {
            if let path = Self.dos(home.appendingPathComponent(p), below: Self.c) { add(AddedProgram(path: path, bookmark: nil)) }
        }
    }
    /// What comes with the app: unpacked once, and again when an update brings another; not when the person took it away.
    private func ship() {
        guard let ours = Bundle.main.url(forResource: "Shipped", withExtension: nil), let all = try? FileManager.default.contentsOfDirectory(at: ours, includingPropertiesForKeys: nil), !all.isEmpty else { return }
        work { [weak self] in
            for f in all {
                let d = try Data(contentsOf: f), key = "shipped." + f.lastPathComponent, hash = SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined(), was = UserDefaults.standard.string(forKey: key)
                let folder = Self.c.appendingPathComponent(Unpacker.folder(for: f.lastPathComponent))
                if was == hash || (was != nil && !FileManager.default.fileExists(atPath: folder.path)) { continue }
                let u = try Self.unpacker.unpack(d, name: f.lastPathComponent, taken: was == nil ? .beside : .replace)
                UserDefaults.standard.set(hash, forKey: key)
                if was == nil { DispatchQueue.main.async { self?.list(Unpacker.likely(u), of: u) } }
            }
        }
    }
    private func work(_ job: @escaping () throws -> Void) {
        guard working == nil else { problem = "Something else is being unpacked. Try again when it is done."; return }
        working = 0
        DispatchQueue.global(qos: .userInitiated).async {
            var why: String?
            do { try job() } catch { why = error.localizedDescription }
            DispatchQueue.main.async { self.working = nil; if let why { self.problem = why }; self.refresh() }
        }
    }
}
