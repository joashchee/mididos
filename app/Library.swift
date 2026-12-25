// What can be run: programs installed on C:, and those the person added.
import SwiftUI
import UniformTypeIdentifiers

extension UTType { static let mdos = UTType(exportedAs: "com.scorelessmusic.mididos.mdos") }

struct Program: Identifiable, Hashable {
    let title: String                                   // shown
    let path: String                                    // in DOS: C:\\PLAYER\\PLAY.EXE
    let drive: String                                   // the host's folder that is C:
    let folder: String                                  // and the one the program is in
    let bundle: String?                                 // the installed bundle's identifier
    var arguments = "", speed = Speed.full              // what its bundle says
    var id: String { drive + path }
    var name: String { String(path.split(separator: "\\").last ?? "") }
    /// Its options are kept under this.
    var key: String { bundle == nil && path.filter({ $0 == "\\" }).count == 1 ? name : path }
    var others: [DosFile] { DosFile.list(folder).filter { !$0.isProgram && !$0.isFolder } }
}

@MainActor final class Library: ObservableObject {
    @Published private(set) var installed: [Manifest] = []
    @Published private(set) var programs: [Program] = []       // the installed bundles'
    @Published private(set) var added: [Program] = []
    /// A program outside the drives, whose folder is still to be allowed.
    @Published var asking: URL?
    @Published private(set) var working: Double?               // an install's progress
    @Published var problem: String?
    @Published var done: String?
    private var kept: [AddedProgram] = [] { didSet { UserDefaults.standard.set(try? JSONEncoder().encode(kept), forKey: "added") } }
    private var folders: [Data: URL] = [:]                     // the outside folders that are open

    nonisolated static let documents = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    nonisolated static let c = documents.appendingPathComponent("DOSBOOT"), d = documents.appendingPathComponent("DOSDATA")
    nonisolated static let store = BundleStore(c: c, records: FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Bundles"))

    init() {
        do { try Self.store.prepare(); try FileManager.default.createDirectory(at: Self.d, withIntermediateDirectories: true) } catch { problem = "The drives could not be made: \(error.localizedDescription)" }
        if let d = UserDefaults.standard.data(forKey: "added") { kept = (try? JSONDecoder().decode([AddedProgram].self, from: d)) ?? [] }
        refresh()
        if let ours = Bundle.main.url(forResource: "Shipped", withExtension: nil) { work { try Self.store.ship(ours) } }
    }
    func refresh() {
        installed = Self.store.installed()
        programs = installed.flatMap { m in m.programs.map { p in
            Program(title: p.name, path: "C:\\" + m.folder + "\\" + p.run.replacingOccurrences(of: "/", with: "\\"), drive: Self.c.path,
                    folder: Self.c.appendingPathComponent(m.folder).appendingPathComponent(p.run).deletingLastPathComponent().path, bundle: m.id, arguments: p.options ?? "", speed: Speed(bundle: p.speed))
        } }
        added = kept.compactMap { a in
            guard let root = root(of: a) else { return nil }
            let inside = a.path.dropFirst(3).split(separator: "\\").dropLast().joined(separator: "/")
            return Program(title: a.title, path: a.path, drive: root.path, folder: inside.isEmpty ? root.path : Self.host(root, String(inside)), bundle: nil)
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
    func isAdded(_ p: Program) -> Bool { p.bundle == nil }
    func forget(_ p: Program) { kept.removeAll { $0.path == p.path && root(of: $0)?.path == p.drive }; refresh() }
    private func add(_ a: AddedProgram) { if !kept.contains(a) { kept.append(a) }; refresh() }
    /// The folder the person allowed for `asking`.
    func allow(_ folder: URL) {
        guard let file = asking else { return }
        asking = nil
        guard folder.startAccessingSecurityScopedResource() else { problem = "This folder cannot be opened."; return }
        guard let path = Self.dos(file, below: folder), let b = try? folder.bookmarkData() else { folder.stopAccessingSecurityScopedResource(); problem = "\(file.lastPathComponent) is not in that folder."; return }
        folders[b] = folder
        add(AddedProgram(title: file.lastPathComponent.uppercased(), path: path, bookmark: b))
    }
    /// A file from the browser, or one opened with the app.
    func open(_ url: URL) {
        let kind = url.pathExtension.lowercased()
        if kind == "mdos" { install(url); return }
        guard ["exe", "com", "bat"].contains(kind) else { problem = "MIDIDOS runs .EXE, .COM and .BAT files, and installs .mDOS files."; return }
        if let path = Self.dos(url, below: Self.c) { add(AddedProgram(title: path.split(separator: "\\").suffix(2).joined(separator: "\\").replacingOccurrences(of: "C:\\", with: ""), path: path, bookmark: nil)) }
        else { asking = url }
    }
    var prompt: Program { Program(title: "DOS prompt", path: "C:\\COMMAND.COM", drive: Self.c.path, folder: Self.c.path, bundle: nil) }
    func install(_ url: URL) {
        work { [weak self] in
            let scoped = url.startAccessingSecurityScopedResource(); defer { if scoped { url.stopAccessingSecurityScopedResource() } }
            let size = (try? url.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0
            guard size < BundleStore.mostBytes else { throw BundleStore.Problem("It is too large.") }
            let m = try Self.store.install(Data(contentsOf: url)) { p in DispatchQueue.main.async { if self?.working != nil { self?.working = p } } }
            DispatchQueue.main.async { self?.done = "\(m.name) \(m.version) is installed." }
        }
    }
    func remove(_ id: String) { work { try Self.store.remove(id); Self.store.noteRemoved(id) } }
    private func work(_ job: @escaping () throws -> Void) {
        guard working == nil else { problem = "Something else is being installed. Try again when it is done."; return }
        working = 0
        DispatchQueue.global(qos: .userInitiated).async {
            var why: String?
            do { try job() } catch { why = error.localizedDescription }
            DispatchQueue.main.async { self.working = nil; if let why { self.problem = why }; self.refresh() }
        }
    }
}
