// What a program is called in the list, and what it is started with: its options as typed after its name in DOS, and how fast its processor is. Kept for each program.
import SwiftUI

struct DosFile: Hashable, Identifiable {
    var id: String { dos }
    let host: String, dos: String, isFolder: Bool
    var isProgram: Bool { !isFolder && (dos.hasSuffix(".EXE") || dos.hasSuffix(".COM") || dos.hasSuffix(".BAT")) }
    static func list(_ folder: String) -> [DosFile] {
        final class Box { var all: [(String, String)] = [] }
        let box = Box()
        machine_names(folder, { user, host, dos in
            guard let user, let host, let dos else { return }
            Unmanaged<Box>.fromOpaque(user).takeUnretainedValue().all.append((String(cString: host), String(cString: dos)))
        }, Unmanaged.passUnretained(box).toOpaque())
        return box.all.map { host, dos in
            var folderThere: ObjCBool = false
            FileManager.default.fileExists(atPath: folder + "/" + host, isDirectory: &folderThere)
            return DosFile(host: host, dos: dos, isFolder: folderThere.boolValue)
        }.sorted { $0.dos < $1.dos }
    }
}
enum Speed: String, CaseIterable, Codable {
    case full, pentium, fast486, slow486, pc386, pc286, xt
    var name: String {
        switch self { case .full: return "As fast as it needs"; case .pentium: return "Pentium"; case .fast486: return "Fast 486"; case .slow486: return "486"; case .pc386: return "386"; case .pc286: return "286 AT"; case .xt: return "PC XT" }
    }
    /// Pentium: enough for nearly all, and on a fast device a fifth of the energy of full speed (measured on a Mac: 0.8 W and 4.1 W), as the processor need not run at its highest clock.
    var mips: Double { switch self { case .full: return 0; case .pentium: return 100; case .fast486: return 50; case .slow486: return 25; case .pc386: return 8; case .pc286: return 2; case .xt: return 0.4 } }
}
struct Options: Codable, Equatable {
    var arguments = "", speed = Speed.full, noVesa = false
    static func of(_ p: Program) -> Options {
        UserDefaults.standard.data(forKey: "options." + p.key).flatMap { try? JSONDecoder().decode(Options.self, from: $0) } ?? Options()
    }
    static func kept(for p: Program) -> Bool { UserDefaults.standard.object(forKey: "options." + p.key) != nil }
    func keep(for p: Program) { UserDefaults.standard.set(try? JSONEncoder().encode(self), forKey: "options." + p.key) }
    var summary: String { [arguments, speed == .full ? "" : speed.name, noVesa ? "No VESA" : ""].filter { !$0.isEmpty }.joined(separator: "  \u{00B7}  ") }
}
extension Options {
    // options kept by an older version lack what came later: that is as if never set, and the rest stays
    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        self.init(arguments: try c.decode(String.self, forKey: .arguments), speed: try c.decode(Speed.self, forKey: .speed), noVesa: try c.decodeIfPresent(Bool.self, forKey: .noVesa) ?? false)
    }
}

/// What the program's runs on this device came to.
struct StatisticsSection: View {
    let key: String
    @State private var s = Statistics()
    @State private var asking = false
    private static let day: DateFormatter = { let f = DateFormatter(); f.dateStyle = .medium; f.timeStyle = .short; return f }()
    private static let heats = ["Cool", "Warm", "Hot", "Too hot"]
    var body: some View {
        Section {
            if s.runs == 0 { Text("Not run yet").foregroundStyle(.secondary) } else {
                row("Times run", "\(s.runs)")
                row("Total time", Statistics.time(s.seconds))
                if s.runs > 1 { row("Average, longest", Statistics.time(s.average) + ", " + Statistics.time(s.longest)) }
                if let d = s.last { row("Last run", Self.day.string(from: d)) }
                if s.runs > 1, let d = s.first { row("First run", Self.day.string(from: d)) }
                if let l = s.load { row("Processor use", "\(l) %, at most \(s.highest) %") }
                if let m = s.mips { row("DOS instructions", "\(m) million a second") }
                if s.bySpeed.count > 1, let u = s.usualSpeed.flatMap(Speed.init) { row("Usual speed", u.name) }
                if s.measured > 0 { row("Trouble keeping up", s.strained == 0 ? "None" : Statistics.time(Double(s.strained))) }
                row("Device at its hottest", Self.heats[min(max(s.hottest, 0), 3)])
                if let b = s.battery { row("Battery", "about \(b) % an hour") }
                if s.crashes > 0 { row("Ended by a fault", "\(s.crashes)") }
            }
            #if MIDIDOS_TESTING
            if s.alone > 0 { row("Runs by themselves", "\(s.alone), " + Statistics.time(s.aloneSeconds)) }
            #endif
            if s != Statistics() { Button("Reset statistics", role: .destructive) { asking = true } }
        } header: { Text("Statistics") } footer: { Text("Of this program on this device. They are kept here and sent nowhere.") }
        .onAppear { s = Statistics.of(key) }
        .confirmationDialog("Reset this program's statistics?", isPresented: $asking, titleVisibility: .visible) { Button("Reset", role: .destructive) { Statistics.forget(key); s = Statistics() } }
    }
    private func row(_ a: String, _ b: String) -> some View { HStack { Text(a); Spacer(minLength: 12); Text(b).foregroundStyle(.secondary).multilineTextAlignment(.trailing) }.accessibilityElement(children: .combine) }
}

struct OptionsView: View {
    let program: Program, files: [DosFile], start: () -> Void
    @Environment(\.dismiss) private var dismiss
    @EnvironmentObject private var library: Library
    @State private var options: Options
    @State private var name: String
    @State private var tip: String?
    private static let most = 120                       // DOS takes 126 after a program's name
    init(program: Program, start: @escaping () -> Void) {
        self.program = program; files = program.others; self.start = start
        _options = State(initialValue: Options.of(program)); _name = State(initialValue: program.title == program.plain ? "" : program.title)
    }
    private func save() { options.keep(for: program); library.rename(program, to: name); dismiss() }
    var body: some View {
        Pages {
            Form {
                if let tip { Section { Label(tip, systemImage: "lightbulb").font(.footnote) } }
                Section { TextField(program.plain, text: $name).autocorrectionDisabled().textInputAutocapitalization(.words).submitLabel(.done)
                        .onChange(of: name) { new in if new.count > AddedProgram.longest { name = String(new.prefix(AddedProgram.longest)) } }
                    if !name.isEmpty { Button("Clear", role: .destructive) { name = "" } }
                } header: { Text("Program name (optional)") } footer: { Text("Shown in the Programs list in place of \(program.plain). The program is \(program.path).") }
                Section { TextField("For example /H or SONG.MID", text: $options.arguments).font(.body.monospaced()).autocorrectionDisabled().textInputAutocapitalization(.characters)
                        .onChange(of: options.arguments) { new in
                            let good = String(new.filter { $0 >= " " && machine_letters(String($0)) }.prefix(Self.most)); if good != new { options.arguments = good }
                        }
                    if !options.arguments.isEmpty { Button("Clear", role: .destructive) { options.arguments = "" } }
                } header: { Text("Options") } footer: { Text("What you would type after \(program.name) in DOS.") }
                Section { Picker("Speed", selection: $options.speed) { ForEach(Speed.allCases, id: \.self) { Text($0.name) } } }
                    footer: { Text("Choose a slower one when a program runs too fast. Pentium saves much battery with programs that keep the processor busy all the time.") }
                Section { Toggle("No VESA", isOn: $options.noVesa) }
                    footer: { Text("Gives the program a plain VGA. Try it when an old game shows a black or wrong picture. Programs that need 640x480 in 256 colours, or more, will not run with it.") }
                StatisticsSection(key: program.key)
                if !files.isEmpty {
                    Section("Add a file") {
                        ForEach(files, id: \.self) { f in
                            Button { options.arguments += (options.arguments.isEmpty || options.arguments.hasSuffix(" ") ? "" : " ") + f.dos } label: {
                                HStack { Text(f.dos).font(.body.monospaced()); if f.host.uppercased() != f.dos { Text(f.host).font(.caption).foregroundStyle(.secondary).lineLimit(1) } }
                            }
                        }
                    }
                }
            }
            .onAppear { tip = library.tip(program) }
            .navigationTitle(program.title).navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("Cancel") { dismiss() } }
                ToolbarItemGroup(placement: .primaryAction) {
                    Button("Save") { save() }
                    Button { save(); start() } label: { Text("Run").bold() }
                }
            }
        }
    }
}
