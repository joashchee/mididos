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
    @State private var chosen: DosFile?                 // whose options are open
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
        .sheet(item: $chosen) { p in OptionsView(program: p, files: session.files) { session.start(p) } }
    }
    private var chooser: some View {
        NavigationStack {
            List {
                if session.programs.isEmpty { Text("Choose a folder with DOS programs. It becomes drive C:.") }
                ForEach(session.programs, id: \.self) { p in
                    HStack {
                        Button { session.start(p) } label: {
                            VStack(alignment: .leading) { Text(p.dos); let s = Options.of(p.dos).summary; if !s.isEmpty { Text(s).font(.caption.monospaced()).foregroundStyle(.secondary).lineLimit(1) } }
                                .frame(maxWidth: .infinity, alignment: .leading).contentShape(Rectangle())
                        }
                        Button { chosen = p } label: { Image(systemName: "slider.horizontal.3").frame(minWidth: 44, minHeight: 32) }.accessibilityLabel("Options for \(p.dos)")
                    }
                    .buttonStyle(.borderless)
                }
                if let last = session.lastRun { Section("Last run") { Text(last).font(.footnote.monospaced()); if let file = session.lastReport { ShareLink("Share the report", item: file) } } }
            }
            .navigationTitle("MIDIDOS")
            .toolbar {
                ToolbarItem(placement: .primaryAction) { Button("Open") { choosing = true } }
                ToolbarItem(placement: .cancellationAction) { Button("Licences") { notices = true } }
            }
        }
    }
}

// Upright: the picture at the top, under the system's own strip (clock, island), and our keyboard always at the bottom.
// On its side: the picture over the whole height, the controls and figures to its left and right.
struct Playing: View {
    @EnvironmentObject var session: Session
    @FocusState private var typing: Bool
    @State private var text = ""
    @AppStorage("touchPad") private var pad = false       // both ways up
    private static let column: CGFloat = 72             // the narrowest a side may be
    var body: some View {
        GeometryReader { area in
            // the safe area's insets count too: the on-screen keyboard must not make an upright screen look like one on its side
            let wide = area.size.width > area.size.height + area.safeAreaInsets.top + area.safeAreaInsets.bottom
            Group { if wide { sideways } else { upright } }
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .ignoresSafeArea(.container, edges: wide ? .vertical : [])
                .statusBarHidden(wide)
                .onChange(of: wide) { now in if !now { typing = false } }          // upright has its own keyboard
        }
        .persistentSystemOverlays(.hidden)
        .defersSystemGestures(on: .vertical)
        .background { typed }                           // outside both layouts, so turning the device keeps the keyboard
    }

    private var upright: some View {
        GeometryReader { area in
            VStack(spacing: 0) {
                screen(in: CGSize(width: area.size.width, height: max(1, area.size.height - 44 - Keyboard.least)), pad: pad)
                HStack { figures; Spacer(); touchMode(" "); Spacer(); stop }.padding(.horizontal, 10).frame(height: 44)
                Spacer(minLength: 0)
                Keyboard().frame(maxHeight: Keyboard.most)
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
                screen(in: picture, pad: pad).frame(height: area.size.height)
                column(side, area.size.height) { figures; key(Key.bar.last!); keyboard; touchMode("\n"); Spacer(minLength: 8); stop }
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
        let w = session.size?.width ?? 640, h = session.size?.height ?? 480, scale = min(area.width / w, area.height / h)
        return CGSize(width: (w * scale * density).rounded(.down) / density, height: (h * scale * density).rounded(.down) / density)
    }
    @ViewBuilder private func screen(in area: CGSize, pad: Bool = false) -> some View {
        let size = fitted(area)
        if session.size != nil {
            TouchSurface(pad: pad, session: session).frame(width: size.width, height: size.height)
        } else { ProgressView("Starting").frame(width: size.width, height: size.height) }
    }

    // ---- the controls
    private func key(_ k: Key) -> some View {
        Button { session.tap(k.code) } label: { Text(k.name).lineLimit(1).minimumScaleFactor(0.7).frame(minWidth: 24, minHeight: 28) }.buttonStyle(.bordered)
    }
    private var keyboard: some View {
        Button { typing.toggle() } label: { Image(systemName: "keyboard").frame(minWidth: 24, minHeight: 28) }.buttonStyle(.bordered).accessibilityLabel("Keyboard")
    }
    private func touchMode(_ between: String) -> some View {       // it says what is on now
        Button { pad.toggle() } label: { Text(pad ? "Touch" + between + "Pad" : "Direct" + between + "Touch").font(.caption2).multilineTextAlignment(.center).lineLimit(2).minimumScaleFactor(0.7).frame(minWidth: 24, minHeight: 28) }
            .buttonStyle(.bordered).accessibilityLabel("Mouse").accessibilityValue(pad ? "Touch Pad" : "Direct Touch")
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

// A PC's keys. One is down for as long as the finger is, and several may be; Shift, Ctrl and Alt stay on for the next key.
struct Keyboard: View {
    @EnvironmentObject var session: Session
    @State private var on: Set<Int32> = []
    static let least: CGFloat = 266, most: CGFloat = 420
    struct Cap { let name: String, shifted: String, code: Int32, width: CGFloat }
    private static func cap(_ n: String, _ c: Int32, _ w: CGFloat = 1, _ s: String? = nil) -> Cap { Cap(name: n, shifted: s ?? n, code: c, width: w) }
    private static func run(_ names: String, _ shifted: String, _ from: Int32) -> [Cap] {
        zip(names, shifted).enumerated().map { Cap(name: String($1.0), shifted: String($1.1), code: from + Int32($0), width: 1) }
    }
    private static let held: Set<Int32> = [0x2A, 0x1D, 0x38]
    private static let rows: [[Cap]] = [
        [cap("Esc", 0x01)] + (1...10).map { cap("F\($0)", 0x3A + Int32($0)) },
        run("1234567890", "!@#$%^&*()", 0x02),
        run("qwertyuiop", "QWERTYUIOP", 0x10),
        run("asdfghjkl;", "ASDFGHJKL:", 0x1E),
        [cap("Shift", 0x2A, 1.5)] + run("zxcvbnm", "ZXCVBNM", 0x2C) + [cap("\u{232B}", 0x0E, 1.5)],
        [cap("`", 0x29, 1, "~"), cap("-", 0x0C, 1, "_"), cap("=", 0x0D, 1, "+"), cap("[", 0x1A, 1, "{"), cap("]", 0x1B, 1, "}"), cap("\\", 0x2B, 1, "|"),
         cap("'", 0x28, 1, "\""), cap(",", 0x33, 1, "<"), cap(".", 0x34, 1, ">"), cap("/", 0x35, 1, "?")],
        [cap("Ctrl", 0x1D, 1.2), cap("Alt", 0x38, 1.1), cap("Tab", 0x0F, 1.1), cap("Space", 0x39, 2), cap("\u{2190}", 0xE04B), cap("\u{2191}", 0xE048), cap("\u{2193}", 0xE050),
         cap("\u{2192}", 0xE04D), cap("Enter", 0x1C, 1.5)]]

    var body: some View {
        GeometryReader { area in
            let height = area.size.height / CGFloat(Self.rows.count)
            VStack(spacing: 0) {
                ForEach(Self.rows.indices, id: \.self) { r in
                    let row = Self.rows[r], unit = area.size.width / row.reduce(0) { $0 + $1.width }
                    HStack(spacing: 0) {
                        ForEach(row, id: \.code) { c in
                            CapView(name: on.contains(0x2A) ? c.shifted : c.name, lit: on.contains(c.code)) { change(c.code, $0) }.frame(width: unit * c.width, height: height)
                        }
                    }
                }
            }
        }
        .background(Color(white: 0.1))
        .onDisappear { on.forEach { session.key($0, false) }; on = [] }
    }
    private func change(_ code: Int32, _ down: Bool) {
        if Self.held.contains(code) {
            guard down else { return }
            if on.remove(code) == nil { on.insert(code); session.key(code, true) } else { session.key(code, false) }
        } else {
            session.key(code, down)
            if !down { on.forEach { session.key($0, false) }; on = [] }
        }
    }
}
struct CapView: View {
    let name: String, lit: Bool, change: (Bool) -> Void
    @GestureState private var down = false              // it falls back by itself when the system takes the touch away, so no key sticks
    var body: some View {
        Text(name).font(.system(size: name.count > 1 ? 13 : 19)).lineLimit(1).minimumScaleFactor(0.6).foregroundStyle(.white)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(RoundedRectangle(cornerRadius: 5).fill(down || lit ? Color.accentColor : Color(white: 0.27)))
            .padding(2).contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).updating($down) { _, state, _ in state = true })
            .onChange(of: down) { change($0) }
            .onDisappear { if down { change(false) } }
            .accessibilityLabel(name).accessibilityAddTraits(.isKeyboardKey)
            .accessibilityAction { change(true); DispatchQueue.main.asyncAfter(deadline: .now() + 0.05) { change(false) } }
    }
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
