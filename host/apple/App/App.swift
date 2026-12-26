// SPDX-License-Identifier: GPL-2.0-or-later
// mididos for macOS, iPadOS and iOS: pick a folder, pick a program, run it.
import CoreMIDI
import SwiftUI
import UniformTypeIdentifiers

@main
enum Main {
    static func main() {
        #if os(macOS)
        // no window: for testing the built app from a terminal (SelfTest.swift)
        if CommandLine.arguments.dropFirst().first == "--selftest" { exit(SelfTest.run(Array(CommandLine.arguments.dropFirst(2)))) }
        #endif
        MididosApp.main()
    }
}

struct MididosApp: App {
    @StateObject private var library = Library()
    @StateObject private var session = Session()

    var body: some Scene {
        #if os(macOS)
        Window("mididos", id: "main") {
            RootView(library: library, session: session).frame(minWidth: 640, minHeight: 480)
        }
        #else
        WindowGroup { RootView(library: library, session: session) }
        #endif
    }
}

/// What is C: (the app's own drive, or a folder chosen, remembered between launches), and the settings.
@MainActor
final class Library: ObservableObject {
    @Published private(set) var folder: URL?             // a chosen one; nil: the app's own C:
    @Published private(set) var programs: [Program] = []
    @Published var problem: String?
    @Published private(set) var unpacking: String?       // the name of the archive being unpacked
    @AppStorage("cycles") var cycles = 8000
    @AppStorage("noVesa") var noVesa = false
    @AppStorage("midiName") var midiName = ""

    private var midi: MIDILink?
    private var opened: URL?
    let drives = Drives.own
    var c: URL { folder ?? drives.c }

    init() {
        do { try drives.make() } catch { problem = "The drives could not be made: \(error.localizedDescription)" }
        defer { if folder == nil { rescan() } }
        if let shipped = Bundle.main.url(forResource: "Shipped", withExtension: nil) {
            let drives = self.drives
            Task.detached {
                let result = Result { try Archive.putShipped(from: shipped, onto: drives) }
                await MainActor.run {
                    if case .failure(let error) = result { self.problem = "A program that comes with mididos could not be put on drive C: \(error.localizedDescription)" }
                    if self.folder == nil { self.rescan() }
                }
            }
        }
        guard let data = UserDefaults.standard.data(forKey: "folder") else { return }
        var stale = false
        #if os(macOS)
        let options: URL.BookmarkResolutionOptions = .withSecurityScope
        #else
        let options: URL.BookmarkResolutionOptions = []
        #endif
        // a folder that is gone is not worth an error at launch: the app's own C: shows
        if let url = try? URL(resolvingBookmarkData: data, options: options, bookmarkDataIsStale: &stale) { use(url, remember: stale) }
    }

    func use(_ url: URL, remember: Bool = true) {
        opened?.stopAccessingSecurityScopedResource()
        opened = url.startAccessingSecurityScopedResource() ? url : nil
        do {
            programs = try Machine.programs(in: url)
            folder = url
        } catch {
            problem = "The folder could not be read: \(error.localizedDescription)"
            return
        }
        guard remember else { return }
        do {
            #if os(macOS)
            let data = try url.bookmarkData(options: .withSecurityScope)
            #else
            let data = try url.bookmarkData()
            #endif
            UserDefaults.standard.set(data, forKey: "folder")
        } catch {
            problem = "The folder will have to be chosen again next time: \(error.localizedDescription)"
        }
    }

    /// Back to the app's own C:.
    func useOwn() {
        opened?.stopAccessingSecurityScopedResource()
        opened = nil
        folder = nil
        UserDefaults.standard.removeObject(forKey: "folder")
        rescan()
    }

    /// A folder is used where it is, as C:. An archive is unpacked into a folder of its own on the app's C:.
    func open(_ url: URL) {
        let scoped = url.startAccessingSecurityScopedResource()
        if (try? url.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true {
            if scoped { url.stopAccessingSecurityScopedResource() }
            return use(url)
        }
        let name = url.lastPathComponent
        unpacking = name
        let drives = self.drives
        Task.detached {
            let result = Result {
                try Archive.unpack(url, onto: drives)
            }
            if scoped { url.stopAccessingSecurityScopedResource() }
            await MainActor.run {
                self.unpacking = nil
                switch result {
                case .success: self.useOwn()
                case .failure(let error): self.problem = "\(name) could not be unpacked. \(error.localizedDescription)"
                }
            }
        }
    }

    func rescan() {
        if let folder { return use(folder, remember: false) }
        // deeper than in a chosen folder, which may be anything: an archive often has folders of its own
        do { programs = try Machine.programs(in: drives.c, depth: 4) } catch { problem = "C: could not be read: \(error.localizedDescription)" }
    }

    func run(_ program: Program, in session: Session) {
        let scratch = FileManager.default.temporaryDirectory
        let destination = MIDIOutput.destinations().first { $0.name == midiName }
        do {
            if midi == nil { midi = try MIDILink() }
            midi?.send(to: destination?.id ?? 0)
        } catch {
            problem = "MIDI could not be started, so the program runs without it."
            mm_set_midi(nil, nil)
        }
        do {
            try drives.make()
            let conf = try Machine.prepare(folder: c, data: drives.d, program: program, cycles: cycles, noVesa: noVesa, midi: destination != nil,
                                           version: Machine.version, scratch: scratch)
            session.start(conf: conf, scratch: scratch)
        } catch {
            problem = error.localizedDescription
        }
    }
}

struct RootView: View {
    @ObservedObject var library: Library
    @ObservedObject var session: Session

    var body: some View {
        Group {
            if session.running { RunView(session: session) } else { StartView(library: library, session: session) }
        }
        // errors float over whatever is showing and stay until acknowledged
        .alert("Problem", isPresented: Binding(get: { session.problem != nil || library.problem != nil },
                                               set: { if !$0 { session.problem = nil; library.problem = nil } })) {
            Button("OK") {}
        } message: {
            Text(session.problem ?? library.problem ?? "")
        }
    }
}

struct StartView: View {
    @ObservedObject var library: Library
    let session: Session
    @State private var choosing = false
    @State private var licences = false
    @State private var destinations: [String] = []

    /// Where the drives are, for copying files in and out. On iPad and iPhone the Files app shows them.
    @ViewBuilder private var showDrives: some View {
        #if os(macOS)
        Button("Show Drives in Finder") { NSWorkspace.shared.activateFileViewerSelecting([library.drives.c, library.drives.d]) }
        #endif
    }

    var body: some View {
        VStack(spacing: 0) {
            if library.folder != nil || !library.programs.isEmpty {
                HStack {
                    Label(library.folder?.lastPathComponent ?? "Drive C:", systemImage: library.folder == nil ? "internaldrive" : "folder").font(.headline)
                    if library.folder != nil { Button("Back to Drive C:") { library.useOwn() } }
                    Spacer()
                    showDrives
                    Button("Open…") { choosing = true }
                }
                .padding()
                if library.programs.isEmpty {
                    Spacer()
                    Text("No DOS programs in this folder. A program is a file ending in .EXE, .COM or .BAT, with a name of "
                         + "up to eight characters.")
                        .multilineTextAlignment(.center).padding()
                    Button("Look Again") { library.rescan() }
                    Spacer()
                } else {
                    List(library.programs) { program in
                        Button { library.run(program, in: session) } label: {
                            Label(program.path, systemImage: "play.fill").frame(maxWidth: .infinity, alignment: .leading)
                                .contentShape(Rectangle())
                        }
                        .buttonStyle(.plain)
                    }
                }
            } else {
                Spacer()
                Text("mididos").font(.largeTitle.bold())
                Text("Runs DOS programs, for their sound and MIDI. Open an archive of one (ZIP, LZH, ARJ, ARC or ZOO), which is unpacked to drive C:, or a folder that holds one. "
                     + "What programs save on drive D: is kept apart from them.")
                    .multilineTextAlignment(.center).padding()
                Button("Open…") { choosing = true }.buttonStyle(.borderedProminent)
                showDrives.padding(.top, 8)
                Spacer()
            }
            Divider()
            HStack {
                Picker("Speed", selection: $library.cycles) {
                    ForEach([3000, 8000, 20000, 80000], id: \.self) { Text("\($0) cycles").tag($0) }
                }
                .fixedSize()
                Toggle("No VESA", isOn: $library.noVesa).fixedSize()
                    .help("A plain VGA. Try it when an old game shows a black screen. Programs that need more than VGA will not run with it.")
                Picker("MIDI", selection: $library.midiName) {
                    Text("None").tag("")
                    ForEach(destinations, id: \.self) { Text($0).tag($0) }
                    if !library.midiName.isEmpty && !destinations.contains(library.midiName) {
                        Text("\(library.midiName) (not there)").tag(library.midiName)
                    }
                }
                Spacer()
                Button("Licences") { licences = true }
            }
            .padding(8)
        }
        #if os(macOS)
        // programs may have been copied in meanwhile
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in if library.problem == nil { library.rescan() } }
        #endif
        .onAppear { destinations = MIDIOutput.destinations().map(\.name) }
        .onReceive(Timer.publish(every: 2, on: .main, in: .common).autoconnect()) { _ in
            destinations = MIDIOutput.destinations().map(\.name)
        }
        .fileImporter(isPresented: $choosing, allowedContentTypes: [.folder] + Archive.kinds.compactMap { UTType(filenameExtension: $0) }) { result in
            switch result {
            case .success(let url): library.open(url)
            case .failure(let error): library.problem = "It could not be opened: \(error.localizedDescription)"
            }
        }
        .disabled(library.unpacking != nil)
        .overlay {
            if let name = library.unpacking {
                ProgressView("Unpacking \(name)").padding().background(.regularMaterial).cornerRadius(8)
            }
        }
        .sheet(isPresented: $licences) { LicencesView() }
    }
}

struct RunView: View {
    @ObservedObject var session: Session
    #if os(iOS)
    @State private var keyboard = false
    #endif

    var body: some View {
        VStack(spacing: 6) {
            HStack {
                Button("Stop") { session.stop() }
                Spacer()
                #if os(iOS)
                Button { keyboard.toggle() } label: { Image(systemName: "keyboard") }
                    .accessibilityLabel("Keyboard")
                #endif
            }
            .padding(.horizontal, 8)
            .padding(.top, 4)
            ZStack {
                #if os(macOS)
                Screen(session: session)
                #else
                Screen(session: session, keyboard: $keyboard)
                #endif
                if !session.started { ProgressView("Starting DOS").padding().background(.regularMaterial).cornerRadius(8) }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            #if os(iOS)
            KeyBar().padding(.bottom, 4)
            #endif
        }
        .background(Color.black.ignoresSafeArea())
        .preferredColorScheme(.dark)
    }
}

struct LicencesView: View {
    @Environment(\.dismiss) private var dismiss
    private let lines: [String] = {
        guard let url = Bundle.main.url(forResource: "LICENCES", withExtension: "txt"),
              let text = try? String(contentsOf: url, encoding: .isoLatin1) else {
            return ["The licences file is missing from this copy of mididos. mididos is free software under the GNU General "
                    + "Public License, version 2 or later: https://www.gnu.org/licenses/old-licenses/gpl-2.0.html"]
        }
        return text.components(separatedBy: "\n")
    }()

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack {
                Text("Licences").font(.headline)
                Spacer()
                Link("Source code", destination: URL(string: "https://github.com/joashchee/mididos")!)
                Button("Done") { dismiss() }.keyboardShortcut(.cancelAction)
            }
            .padding()
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 0) {
                    ForEach(lines.indices, id: \.self) { Text(lines[$0].isEmpty ? " " : lines[$0]) }
                }
                .font(.system(.caption, design: .monospaced))
                .textSelection(.enabled)
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal)
            }
        }
        #if os(macOS)
        .frame(width: 760, height: 520)
        #endif
    }
}
