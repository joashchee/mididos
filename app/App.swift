// MIDIDOS for iPhone and iPad: choose a folder, run a program from it.
import SwiftUI
import UniformTypeIdentifiers

@main struct MididosApp: App {
    @StateObject private var session = Session()
    var body: some Scene { WindowGroup { Root().environmentObject(session).preferredColorScheme(.dark) } }
}

struct Root: View {
    @EnvironmentObject var session: Session
    @State private var choosing = false
    @State private var notices = false
    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            if session.running { Playing() } else { chooser }
            if let problem = session.problem {          // floats over everything until it is acknowledged
                Color.black.opacity(0.6).ignoresSafeArea()
                VStack(spacing: 16) { Text(problem).multilineTextAlignment(.center); Button("OK") { session.problem = nil }.buttonStyle(.borderedProminent) }
                    .padding(24).background(Color(red: 0.55, green: 0.1, blue: 0.1)).cornerRadius(12).padding()
            }
        }
        .fileImporter(isPresented: $choosing, allowedContentTypes: [.folder]) { result in
            switch result { case .success(let url): session.open(url); case .failure(let e): session.problem = e.localizedDescription }
        }
        .sheet(isPresented: $notices) { Notices() }
    }
    private var chooser: some View {
        NavigationStack {
            List {
                if session.programs.isEmpty { Text("Choose a folder with DOS programs. It becomes drive C:.") }
                ForEach(session.programs, id: \.self) { p in Button(p) { session.start(p) } }
                if let last = session.lastRun { Section("Last run") { Text(last).font(.footnote.monospaced()) } }
            }
            .navigationTitle("MIDIDOS")
            .toolbar {
                ToolbarItem(placement: .primaryAction) { Button("Open") { choosing = true } }
                ToolbarItem(placement: .cancellationAction) { Button("Licences") { notices = true } }
            }
        }
    }
}

struct Playing: View {
    @EnvironmentObject var session: Session
    @FocusState private var typing: Bool
    @State private var text = ""
    var body: some View {
        VStack(spacing: 0) {
            GeometryReader { area in
                if let image = session.image {
                    let scale = min(area.size.width / CGFloat(image.width), area.size.height / CGFloat(image.height))
                    let size = CGSize(width: CGFloat(image.width) * scale, height: CGFloat(image.height) * scale)
                    Image(decorative: image, scale: 1).resizable().interpolation(.none).frame(width: size.width, height: size.height)
                        .gesture(DragGesture(minimumDistance: 0)
                            .onChanged { session.touch($0.location, in: size, down: true) }
                            .onEnded { session.touch($0.location, in: size, down: false) })
                        .position(x: area.size.width / 2, y: area.size.height / 2)
                } else { ProgressView("Starting").frame(maxWidth: .infinity, maxHeight: .infinity) }
            }
            HStack {
                ForEach(Key.bar, id: \.name) { k in Button(k.name) { session.tap(k.code) }.buttonStyle(.bordered) }
                Button { typing.toggle() } label: { Image(systemName: "keyboard") }.accessibilityLabel("Keyboard")
                Spacer()
                Text(session.load).font(.caption.monospaced()).foregroundStyle(.secondary)
                Button("Stop") { session.stop() }.buttonStyle(.borderedProminent)
            }
            .padding(6)
            TextField("", text: $text).focused($typing).frame(width: 1, height: 1).opacity(0.01).autocorrectionDisabled().textInputAutocapitalization(.never)
                .onChange(of: text) { new in new.forEach(session.type); if !new.isEmpty { text = "" } }
                .onSubmit { session.tap(0x1C); typing = true }
        }
    }
}

struct Key {
    let name: String, code: Int32
    static let bar = [Key(name: "Esc", code: 0x01), Key(name: "\u{2190}", code: 0xE04B), Key(name: "\u{2191}", code: 0xE048), Key(name: "\u{2193}", code: 0xE050), Key(name: "\u{2192}", code: 0xE04D), Key(name: "Enter", code: 0x1C)]
}

struct Notices: View {
    @Environment(\.dismiss) private var dismiss
    private let lines = (Bundle.main.url(forResource: "LICENCES", withExtension: "txt").flatMap { try? String(contentsOf: $0, encoding: .utf8) } ?? "The licences file is missing from this copy.").components(separatedBy: "\n")
    var body: some View {
        NavigationStack {
            ScrollView { LazyVStack(alignment: .leading) { ForEach(lines.indices, id: \.self) { Text(lines[$0].isEmpty ? " " : lines[$0]) } }.font(.caption.monospaced()).padding() }
                .navigationTitle("Licences").toolbar { Button("Done") { dismiss() } }
        }
    }
}
