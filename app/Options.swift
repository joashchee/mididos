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
    case full, fast486, slow486, pc386, pc286, xt
    var name: String {
        switch self { case .full: return "As fast as it needs"; case .fast486: return "Fast 486"; case .slow486: return "486"; case .pc386: return "386"; case .pc286: return "286 AT"; case .xt: return "PC XT" }
    }
    var mips: Double { switch self { case .full: return 0; case .fast486: return 50; case .slow486: return 25; case .pc386: return 8; case .pc286: return 2; case .xt: return 0.4 } }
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
                    footer: { Text("Choose a slower one when a program runs too fast, or keeps the processor busy for nothing.") }
                Section { Toggle("No VESA", isOn: $options.noVesa) }
                    footer: { Text("Gives the program a plain VGA. Try it when an old game shows a black or wrong picture. Programs that need 640x480 in 256 colours, or more, will not run with it.") }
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
