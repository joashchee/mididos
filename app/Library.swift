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

struct Taken { let url: URL, folder: String, arrived: Bool }
/// `listed`: the path in DOS of the one that went into the list by itself, when it was not there before.
struct Found: Identifiable { let unpacked: Unpacker.Unpacked; var arrived = false, installed = false, listed: String?; var id: String { unpacked.folder } }

@MainActor final class Library: ObservableObject {
    @Published private(set) var added: [Program] = []
    /// A program outside the drives, whose folder is still to be allowed.
    @Published var asking: URL?
    /// An archive that is a program too: to be unpacked, or run.
    @Published var either: URL?
    /// An archive whose folder C: has already.
    @Published var taken: Taken? { didSet { next() } }
    /// What was unpacked, with its programs to choose from.
    @Published var found: Found? { didSet { next() } }
    /// An archive that came by AirDrop or from another app: unpacked, and its likeliest program in the list.
    @Published var arrival: Found? { didSet { next() } }
    @Published private(set) var working: Double?               // the unpacking's progress
    @Published var problem: String?
    @Published var done: String?
    private var kept: [AddedProgram] = [] { didSet { UserDefaults.standard.set(try? JSONEncoder().encode(kept), forKey: "added") } }
    private var jobs: [() throws -> Void] = [], showing = false   // one after another, and each answered before the next
    private var folders: [Data: URL] = [:]                     // the outside folders that are open

    nonisolated static let documents = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    nonisolated static let c = documents.appendingPathComponent("DOSBOOT"), d = documents.appendingPathComponent("DOSDATA")
    nonisolated static let unpacker = Unpacker(c: c, work: FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Unpacking"), known: known)
    nonisolated static let known = Known.read(Bundle.main.url(forResource: "programs", withExtension: "tsv").flatMap { try? String(contentsOf: $0, encoding: .utf8) } ?? "")
    /// What an installer or a setup asks for.
    nonisolated static let cards = "If it asks for a sound card: Sound Blaster 16 at 220, IRQ 7, DMA 1, high DMA 5; General MIDI at 330; UltraSound at 240, IRQ 5, DMA 3."

    init() {
        do { for f in [Self.c, Self.d] { try FileManager.default.createDirectory(at: f, withIntermediateDirectories: true) } } catch { problem = "The drives could not be made: \(error.localizedDescription)" }
        if let d = UserDefaults.standard.data(forKey: "added") { kept = (try? JSONDecoder().decode([AddedProgram].self, from: d)) ?? [] }
        refresh()
        try? FileManager.default.removeItem(at: Self.unpacker.work)               // what an ended app left half done
        ship()
        #if MIDIDOS_TESTING
        putTrials()
        #endif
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
    /// A file from the browser, or one sent to the app (AirDrop, Files, the share button; `arrived`): a program, or an archive.
    func open(_ url: URL, arrived: Bool = false) {
        let kind = url.pathExtension.lowercased()
        if kind == "bat" { program(url); return }
        guard ["exe", "com"].contains(kind) else { unpack(url, arrived: arrived); return }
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
    func unpack(_ url: URL, _ how: Unpacker.Taken = .ask, arrived: Bool = false) {
        work { [weak self] in
            do {
                let u = try Self.unpacker.unpack(Self.read(url), name: url.lastPathComponent, taken: how) { p in DispatchQueue.main.async { if self?.working != nil { self?.working = p } } }
                if arrived { Self.dropCopy(url) }
                self?.show { me in
                    if u.programs.isEmpty { me.done = "It is unpacked to C:\\\(u.folder). There is no .EXE, .COM or .BAT in it." }
                    else if arrived, let best = u.best { me.arrive(u, best) }
                    else { me.found = Found(unpacked: u) }
                }
            } catch let e as Unpacker.Exists { self?.show { $0.taken = Taken(url: url, folder: e.folder, arrived: arrived) } }
        }
    }
    /// What came by AirDrop from another app may be a copy in our own Inbox: not needed once it is unpacked.
    nonisolated private static func dropCopy(_ url: URL) {
        let inbox = documents.appendingPathComponent("Inbox").resolvingSymlinksInPath().path + "/"
        if url.resolvingSymlinksInPath().path.hasPrefix(inbox) { try? FileManager.default.removeItem(at: url) }
    }
    /// A window for the person, once the one before it is gone; the next job waits until it is answered.
    nonisolated private func show(_ what: @escaping @MainActor (Library) -> Void) {
        DispatchQueue.main.async {
            self.showing = true
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { what(self); self.showing = false; self.next() }
        }
    }
    /// Its likeliest program goes into the list, and with a known one what belongs to it (a sound setup).
    private func arrive(_ u: Unpacker.Unpacked, _ best: String, installed: Bool = false) {
        let new = list(Set([best] + (u.known?.extras.map(\.program) ?? [])), of: u), path = Self.dos(Self.c.appendingPathComponent(u.folder).appendingPathComponent(best), below: Self.c)
        arrival = Found(unpacked: u, arrived: true, installed: installed, listed: new.first { $0 == path })
    }
    // ---- what a program that ran has installed on C:
    private var before: [String: Set<String>]?, installer: String?
    func began(_ p: Program?) {
        before = nil; installer = nil
        guard let p, p.drive == Self.c.path else { return }
        if Guess.installs(p.path.replacingOccurrences(of: "\\", with: "/")) { installer = p.path.split(separator: "\\").dropFirst().first.map(String.init) }
        DispatchQueue.global(qos: .utility).async { let all = Self.unpacker.folders(); DispatchQueue.main.async { self.before = all } }
    }
    func ended() {
        guard let was = before else { return }
        let home = installer; before = nil
        DispatchQueue.global(qos: .userInitiated).async {
            for f in Unpacker.brought(was, Self.unpacker.folders(), home: home) {
                let u = Self.unpacker.look(f); guard let best = u.best, !Guess.installs(best) else { continue }
                self.work { [weak self] in self?.show { $0.arrive(u, best, installed: true) } }
            }
        }
    }
    /// What is known of a program in the list.
    func tip(_ p: Program) -> String? {
        #if MIDIDOS_TESTING
        if let t = Trial.all.first(where: { "C:\\\($0.folder)\\\($0.program)" == p.path }) { return "To try: " + t.check }
        #endif
        let m = Known.find(Self.known, in: DosFile.list(p.folder).filter { !$0.isFolder }.map(\.dos))
        return m.flatMap { $0.program == p.name && !$0.known.tip.isEmpty ? $0.known.tip : nil } ?? (Guess.installs(p.name) || Guess.helper(p.plain) ? Self.cards : nil)
    }
    /// The panel a program is best with, when it is a known one: a piano or a gamepad.
    nonisolated static func kind(_ p: Program) -> Panel? {
        Known.find(known, in: DosFile.list(p.folder).filter { !$0.isFolder }.map(\.dos)).flatMap { Panel(rawValue: $0.known.panel) }
    }
    /// Another program than the one that was guessed.
    func choose(_ programs: Set<String>, of f: Found) {
        let now = list(programs, of: f.unpacked)
        guard let was = f.listed, !now.contains(was), let i = kept.firstIndex(where: { $0.path == was && $0.bookmark == nil }) else { return }
        if !programs.contains(where: { Self.dos(Self.c.appendingPathComponent(f.unpacked.folder).appendingPathComponent($0), below: Self.c) == was }) { kept.remove(at: i); refresh() }
    }
    /// The programs ticked, put in the list. Gives the DOS paths of those that were not in it.
    @discardableResult func list(_ programs: Set<String>, of u: Unpacker.Unpacked) -> [String] {
        let home = Self.c.appendingPathComponent(u.folder); var new: [String] = []
        for p in u.programs where programs.contains(p) {
            if let path = Self.dos(home.appendingPathComponent(p), below: Self.c) {
                var a = AddedProgram(path: path, bookmark: nil)
                if kept.contains(where: a.sameProgram) { continue }
                new.append(path); a.name = p == u.known?.program ? u.known?.known.name : u.known?.extras.first { $0.program == p }?.name; add(a)
                // a known one's speed, unless the person has set one for this program before
                if p == u.known?.program, let speed = u.known.flatMap({ Speed(rawValue: $0.known.speed) }), let shown = added.first(where: { $0.path == path && $0.drive == Self.c.path }), !Options.kept(for: shown) {
                    Options(speed: speed).keep(for: shown)
                }
            }
        }
        return new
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
                if was == nil { DispatchQueue.main.async { self?.list(Set([u.best].compactMap { $0 }), of: u) } }
            }
        }
    }
    #if MIDIDOS_TESTING
    /// The testing build's programs: each unpacked once, and put in the list with its options.
    private func putTrials() {
        guard let home = Trial.home else { return }
        // files of every type the programs open: D:\TESTFILE
        work { [weak self] in
            let from = home.appendingPathComponent("TESTFILE.zip"); guard let d = try? Data(contentsOf: from) else { return }
            let hash = SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined()
            if UserDefaults.standard.string(forKey: "testfiles") == hash, FileManager.default.fileExists(atPath: Self.d.appendingPathComponent("TESTFILE").path) { return }
            _ = try Unpacker(c: Self.d, work: Self.unpacker.work).unpack(d, name: "TESTFILE.zip", taken: .replace) { p in DispatchQueue.main.async { if self?.working != nil { self?.working = p } } }
            UserDefaults.standard.set(hash, forKey: "testfiles")
        }
        for t in Trial.all {
            work { [weak self] in
                let d = try Data(contentsOf: home.appendingPathComponent(t.folder + ".zip")), key = "trial." + t.folder, hash = SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined() + t.speed + t.arguments         // set up anew when the list says otherwise
                if UserDefaults.standard.string(forKey: key) == hash { return }
                let u = try Self.unpacker.unpack(d, name: t.folder + ".zip", taken: .replace) { p in DispatchQueue.main.async { if self?.working != nil { self?.working = p } } }
                UserDefaults.standard.set(hash, forKey: key)
                DispatchQueue.main.async {
                    guard let self else { return }
                    self.list([t.program], of: u)
                    guard let p = self.added.first(where: { $0.path == "C:\\\(u.folder)\\\(t.program)" && $0.drive == Self.c.path }) else { self.problem = "\(t.folder): \(t.program) is not there."; return }
                    self.rename(p, to: t.title); Options(arguments: t.arguments, speed: Speed(rawValue: t.speed) ?? .full).keep(for: p)
                }
            }
        }
    }
    #endif
    nonisolated private func work(_ job: @escaping () throws -> Void) {
        DispatchQueue.main.async { self.jobs.append(job); self.next() }
    }
    private func next() {
        guard working == nil, !showing, taken == nil, found == nil, arrival == nil, !jobs.isEmpty else { return }
        let job = jobs.removeFirst(); working = 0
        DispatchQueue.global(qos: .userInitiated).async {
            var why: String?
            do { try job() } catch { why = error.localizedDescription }
            DispatchQueue.main.async { self.working = nil; if let why { self.problem = [self.problem, why].compactMap { $0 }.joined(separator: "\n") }; self.refresh(); self.next() }
        }
    }
}
