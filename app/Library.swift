// What can be run: programs installed on C:, other programs the person put there, and those of a folder they opened.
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
    @Published private(set) var loose: [Program] = []
    @Published private(set) var opened: [Program] = []
    @Published private(set) var working: Double?               // an install's progress
    @Published var problem: String?
    @Published var done: String?
    private var folder: URL?

    nonisolated static let documents = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    nonisolated static let c = documents.appendingPathComponent("DOSBOOT"), d = documents.appendingPathComponent("DOSDATA")
    nonisolated static let store = BundleStore(c: c, records: FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Bundles"))

    init() {
        do { try Self.store.prepare(); try FileManager.default.createDirectory(at: Self.d, withIntermediateDirectories: true) } catch { problem = "The drives could not be made: \(error.localizedDescription)" }
        refresh()
        if let ours = Bundle.main.url(forResource: "Shipped", withExtension: nil) { work { try Self.store.ship(ours) } }
    }
    func refresh() {
        installed = Self.store.installed()
        programs = installed.flatMap { m in m.programs.map { p in
            Program(title: p.name, path: "C:\\" + m.folder + "\\" + p.run.replacingOccurrences(of: "/", with: "\\"), drive: Self.c.path,
                    folder: Self.c.appendingPathComponent(m.folder).appendingPathComponent(p.run).deletingLastPathComponent().path, bundle: m.id, arguments: p.options ?? "", speed: Speed(bundle: p.speed))
        } }
        let ours = Set(installed.map(\.folder))
        loose = Self.runnable(Self.c.path, "") + DosFile.list(Self.c.path).filter { $0.isFolder && !ours.contains($0.dos) }.flatMap { Self.runnable(Self.c.path + "/" + $0.host, $0.dos + "\\") }
        if let folder { opened = Self.runnable(folder.path, "") }
    }
    private static func runnable(_ host: String, _ dos: String) -> [Program] {
        DosFile.list(host).filter(\.isProgram).map { Program(title: dos + $0.dos, path: "C:\\" + dos + $0.dos, drive: dos.isEmpty ? host : c.path, folder: host, bundle: nil) }
    }
    func open(_ url: URL) {
        if url.pathExtension.lowercased() == "mdos" { install(url); return }
        folder?.stopAccessingSecurityScopedResource(); folder = nil; opened = []
        guard url.startAccessingSecurityScopedResource() else { problem = "This folder cannot be opened."; return }
        folder = url; refresh()
        if opened.isEmpty { problem = "There is no DOS program (.EXE or .COM) in this folder." }
    }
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
