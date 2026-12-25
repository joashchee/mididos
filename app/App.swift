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

// Upright: the picture at the top, under the system's own strip (clock, island), and the controls below it.
// On its side: the picture over the whole height, the controls and figures to its left and right.
struct Playing: View {
    @EnvironmentObject var session: Session
    @FocusState private var typing: Bool
    @State private var text = ""
    private static let column: CGFloat = 72             // the narrowest a side may be
    var body: some View {
        GeometryReader { area in
            // the safe area's insets count too: the on-screen keyboard must not make an upright screen look like one on its side
            let wide = area.size.width > area.size.height + area.safeAreaInsets.top + area.safeAreaInsets.bottom
            Group { if wide { sideways } else { upright } }
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .ignoresSafeArea(.container, edges: wide ? .vertical : [])
                .statusBarHidden(wide)
        }
        .persistentSystemOverlays(.hidden)
        .defersSystemGestures(on: .vertical)
        .background { typed }                           // outside both layouts, so turning the device keeps the keyboard
    }

    private var upright: some View {
        GeometryReader { area in
            VStack(spacing: 0) {
                screen(in: CGSize(width: area.size.width, height: max(1, area.size.height - 108)))
                VStack(spacing: 8) {                     // two rows: one is too wide for an iPhone
                    HStack(spacing: 6) { ForEach(Key.bar, id: \.name) { key($0) } }
                    HStack { keyboard; Spacer(); figures; Spacer(); stop }
                }
                .padding(8)
                Spacer(minLength: 0)
            }
            .frame(width: area.size.width)
        }
    }
    private var sideways: some View {
        GeometryReader { area in
            let picture = fitted(CGSize(width: max(1, area.size.width - 2 * Self.column), height: area.size.height))
            let side = (area.size.width - picture.width) / 2
            HStack(spacing: 0) {
                column(side, area.size.height) { ForEach(Key.bar.dropLast(), id: \.name) { key($0) } }
                screen(in: picture).frame(height: area.size.height)
                column(side, area.size.height) { figures; key(Key.bar.last!); keyboard; Spacer(minLength: 12); stop }
            }
        }
    }
    private func column<Content: View>(_ width: CGFloat, _ height: CGFloat, @ViewBuilder _ content: () -> Content) -> some View {
        ScrollView(showsIndicators: false) {            // it scrolls only when the on-screen keyboard leaves too little height
            VStack(spacing: 10) { content() }.padding(.vertical, 16).frame(width: width).frame(minHeight: height)
        }
        .frame(width: width, height: height)
    }

    // ---- the picture, as large as it fits, on whole device pixels
    @Environment(\.displayScale) private var density
    private func fitted(_ area: CGSize) -> CGSize {
        let w = CGFloat(session.image?.width ?? 640), h = CGFloat(session.image?.height ?? 480), scale = min(area.width / w, area.height / h)
        return CGSize(width: (w * scale * density).rounded(.down) / density, height: (h * scale * density).rounded(.down) / density)
    }
    @ViewBuilder private func screen(in area: CGSize) -> some View {
        let size = fitted(area)
        if let image = session.image {
            Image(decorative: image, scale: 1).resizable().interpolation(.none).frame(width: size.width, height: size.height)
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0)
                    .onChanged { session.touch($0.location, in: size, down: true) }
                    .onEnded { session.touch($0.location, in: size, down: false) })
        } else { ProgressView("Starting").frame(width: size.width, height: size.height) }
    }

    // ---- the controls
    private func key(_ k: Key) -> some View {
        Button { session.tap(k.code) } label: { Text(k.name).lineLimit(1).minimumScaleFactor(0.7).frame(minWidth: 24, minHeight: 28) }.buttonStyle(.bordered)
    }
    private var keyboard: some View {
        Button { typing.toggle() } label: { Image(systemName: "keyboard").frame(minWidth: 24, minHeight: 28) }.buttonStyle(.bordered).accessibilityLabel("Keyboard")
    }
    private var figures: some View { Text(session.load).font(.caption.monospaced()).foregroundStyle(.secondary).lineLimit(1).accessibilityLabel("Processor \(session.load)") }
    private var stop: some View {
        Button { session.stop() } label: { Text("Stop").lineLimit(1).minimumScaleFactor(0.7).frame(minHeight: 28) }.buttonStyle(.borderedProminent)
    }
    private var typed: some View {
        TextField("", text: $text).focused($typing).frame(width: 1, height: 1).opacity(0.01).autocorrectionDisabled().textInputAutocapitalization(.never)
            .onChange(of: text) { new in new.forEach(session.type); if !new.isEmpty { text = "" } }
            .onSubmit { session.tap(0x1C); typing = true }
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
