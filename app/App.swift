// MIDIDOS for iPhone and iPad: choose a folder, run a program from it.
import SwiftUI
import UniformTypeIdentifiers

@main struct MididosApp: App {
    @StateObject private var session = Session()
    @StateObject private var library = Library()
    @StateObject private var midi = MIDIDevices()
    @StateObject private var device = Device()
    #if MIDIDOS_TESTING
    @StateObject private var suite = Suite()
    @StateObject private var endurance = Endurance()
    #endif
    var body: some Scene { WindowGroup { root.environmentObject(session).environmentObject(library).environmentObject(midi).environmentObject(device).onAppear { session.midi = midi; session.device = device }.onOpenURL { library.open($0, arrived: true) }.preferredColorScheme(.dark) } }
    private var root: some View {
        #if MIDIDOS_TESTING
        Root().environmentObject(suite).environmentObject(endurance).onAppear { suite.session = session; suite.library = library }
        #else
        Root()
        #endif
    }
}

struct Root: View {
    @EnvironmentObject var session: Session
    @EnvironmentObject var library: Library
    @EnvironmentObject var midi: MIDIDevices
    @EnvironmentObject var device: Device
    @State private var about = false
    @State private var devices = false
    @State private var choosing = false
    @State private var picked: URL?                     // opened once the browser is gone: a window that comes while another goes is lost
    @State private var allowing = false
    @State private var notices = false
    @State private var privacy = false
    @State private var chosen: Program?                 // whose options are open
    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            if session.running { Playing() } else { chooser }
            if device.measuring && !about {                     // the first start: two seconds
                Color.black.opacity(0.6).ignoresSafeArea()
                VStack(spacing: 12) { ProgressView(); Text("Measuring how fast this device is") }.padding(24).background(Color(white: 0.15)).cornerRadius(12)
            }
            if let a = device.advice, !session.running {
                Color.black.opacity(0.6).ignoresSafeArea()
                VStack(spacing: 16) {
                    Text(a.text).multilineTextAlignment(.center)
                    Button(a.action) { a.act(); device.advice = nil; library.refresh() }.buttonStyle(.borderedProminent)
                    Button("Leave it as it is") { device.advice = nil }
                }
                .padding(24).background(Color(white: 0.15)).cornerRadius(12).padding()
            }
            if let done = library.working {
                Color.black.opacity(0.6).ignoresSafeArea()
                VStack(spacing: 12) { Text("Unpacking"); ProgressView(value: done).frame(width: 200) }.padding(24).background(Color(white: 0.15)).cornerRadius(12)
            }
            if let said = session.problem ?? library.problem { note(said, bad: true) { session.problem = nil; library.problem = nil } }      // over everything until it is acknowledged
            else if let f = library.arrival, let best = f.unpacked.best { arrived(f, best) }
            else if let said = library.done { note(said, bad: false) { library.done = nil } }
        }
        .sheet(isPresented: $choosing, onDismiss: { if let u = picked { picked = nil; library.open(u) } }) { Browser(types: Browser.programs, start: Library.c) { picked = $0 }.ignoresSafeArea() }
        .sheet(isPresented: $allowing) { Browser(types: [.folder], start: library.asking?.deletingLastPathComponent()) { library.allow($0) }.ignoresSafeArea() }
        .alert("Allow its folder", isPresented: Binding(get: { library.asking != nil && !allowing }, set: { _ in })) {
            Button("Choose the folder") { allowing = true }
            Button("Cancel", role: .cancel) { library.asking = nil }
        } message: { Text("\(library.asking?.lastPathComponent ?? "") needs the other files beside it. In the next window tap Open: its folder is C: for this program.") }
        .onChange(of: allowing) { open in if !open { DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { library.asking = nil } } }
        .sheet(isPresented: $notices) { Notices() }
        .sheet(isPresented: $privacy) { PrivacyView() }
        .sheet(isPresented: $devices) { MIDIView() }
        .sheet(isPresented: $about) { DeviceView() }
        .sheet(item: $chosen) { p in OptionsView(program: p) { session.start(p) } }
        .sheet(item: $library.found) { f in FoundView(f) { library.choose($0, of: f) } }
        .alert("It unpacks itself", isPresented: Binding(get: { library.either != nil }, set: { if !$0 { library.either = nil } }), presenting: library.either) { u in
            Button("Unpack it") { library.unpack(u) }
            Button("Add it as a program") { library.program(u) }
            Button("Cancel", role: .cancel) { }
        } message: { u in Text("\(u.lastPathComponent) is an archive and a program in one.") }
        .alert(library.taken.map { "C:\\\($0.folder) is there already" } ?? "", isPresented: Binding(get: { library.taken != nil }, set: { if !$0 { library.taken = nil } }), presenting: library.taken) { t in
            Button("Replace its files") { library.unpack(t.url, .replace, arrived: t.arrived) }
            Button("Keep both") { library.unpack(t.url, .beside, arrived: t.arrived) }
            Button("Cancel", role: .cancel) { }
        } message: { _ in Text("Files of the same name are replaced, settings among them. Everything else in the folder stays.") }
        .onChange(of: session.running) { on in
            #if MIDIDOS_TESTING
            if session.attempt != nil { return }                 // what a run by itself installed is asked of nobody
            #endif
            if on { library.began(session.program) } else { library.refresh(); library.ended() }
        }
        #if MIDIDOS_TESTING
        .sheet(isPresented: Binding(get: { session.judging != nil }, set: { if !$0 { session.judging = nil } })) {
            if let f = session.judging { HeardView(file: f, title: session.program?.title ?? "it") { session.judging = nil } }
        }
        #endif
    }
    private func note(_ said: String, bad: Bool, _ ok: @escaping () -> Void) -> some View {
        ZStack {
            Color.black.opacity(0.6).ignoresSafeArea()
            VStack(spacing: 16) { Text(said).multilineTextAlignment(.center); Button("OK", action: ok).buttonStyle(.borderedProminent) }
                .padding(24).background(bad ? Color(red: 0.55, green: 0.1, blue: 0.1) : Color(white: 0.15)).cornerRadius(12).padding()
        }
    }
    private func arrived(_ f: Found, _ best: String) -> some View {
        ZStack {
            Color.black.opacity(0.6).ignoresSafeArea()
            VStack(spacing: 16) {
                let file = best.replacingOccurrences(of: "/", with: "\\"), known = f.unpacked.known.flatMap { $0.program == best ? $0.known : nil }
                Text(Guess.installs(best) ? "\(f.unpacked.folder) has an installer, \(file). Run it from your Programs list: what it installs goes into the list when you leave it."
                    : (f.installed ? "\(known?.name ?? f.unpacked.folder) was installed, and is" : "\(known?.name ?? f.unpacked.folder) is") + " in your Programs list. It starts \(file).").multilineTextAlignment(.center)
                if let known, !known.tip.isEmpty { Text(known.tip).font(.footnote).multilineTextAlignment(.center) }
                if Guess.installs(best) || known.map({ !$0.also.isEmpty }) == true { Text(Library.cards).font(.footnote).foregroundStyle(.secondary).multilineTextAlignment(.center) }
                Button("OK") { library.arrival = nil }.buttonStyle(.borderedProminent)
                if f.unpacked.programs.count > 1 { Button("Choose another program\u{2026}") { library.found = f; library.arrival = nil } }
            }
            .padding(24).background(Color(white: 0.15)).cornerRadius(12).padding()
        }
    }
    private var chooser: some View {
        Pages {
            List {
                #if MIDIDOS_TESTING
                TestingSection()
                #endif
                Section("Programs") {
                    #if MIDIDOS_TESTING
                    ForEach(library.added) { p in tried(p, Statistics.of(p.key)) }
                    #else
                    ForEach(library.added) { row($0) }
                    #endif
                    Button { choosing = true } label: { Label("Add DOS Program\u{2026}", systemImage: "plus") }
                }
                Section { Button { session.start(library.prompt) } label: { Label("DOS prompt", systemImage: "terminal") } } footer: { Text("Type EXIT to come back.") }
                Section { Button { devices = true } label: { HStack { Text("MIDI plays on").foregroundStyle(.primary); Spacer(); Text(midi.playing?.name ?? "Built-in synthesizer").foregroundStyle(.secondary).lineLimit(1) } }
                    Button { about = true } label: { HStack { VStack(alignment: .leading) { Text(device.name).foregroundStyle(.primary); Text(device.verdict).font(.caption).foregroundStyle(.secondary) }; Spacer(); Text(device.level.name).foregroundStyle(.secondary) } }
                }
                if let last = session.lastRun { Section("Last run") { Text(last).font(.footnote.monospaced()); if let file = session.lastReport { ShareButton(title: "Share the report", file: file) } } }
                Section { } footer: { Text("Your drives are in the Files app, under On My \(UIDevice.current.model), MIDIDOS: C: is DOSBOOT, for programs, and D: is DOSDATA, for what you make.") }
            }
            .refreshable { library.refresh() }
            .navigationTitle("MIDIDOS")
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("Licences") { notices = true } }
                ToolbarItem(placement: .primaryAction) { Button("Privacy") { privacy = true } }
            }
        }
    }
    #if MIDIDOS_TESTING
    /// Green: a person has run it. Blue: only the runs by themselves have.
    private func tried(_ p: Program, _ t: Statistics) -> some View {
        row(p).listRowBackground(t.runs > 0 ? Color(red: 0.08, green: 0.32, blue: 0.16) : t.alone > 0 ? Color(red: 0.10, green: 0.20, blue: 0.40) : nil)
            .accessibilityValue(t.runs > 0 ? "tried" : t.alone > 0 ? "run by itself only" : "not tried")
    }
    #endif
    private func row(_ p: Program) -> some View {
        HStack {
            Button { session.start(p) } label: {
                VStack(alignment: .leading) {
                    Text(p.title)
                    let s = Options.of(p).summary; if !s.isEmpty { Text(s).font(.caption.monospaced()).foregroundStyle(.secondary).lineLimit(1) }
                }
                .frame(maxWidth: .infinity, alignment: .leading).contentShape(Rectangle())
            }
            Button { chosen = p } label: { Image(systemName: "slider.horizontal.3").frame(minWidth: 44, minHeight: 32) }.accessibilityLabel("Options for \(p.title)")
        }
        .buttonStyle(.borderless)
        .swipeActions {
            Button("Remove") { library.forget(p) }.tint(.red)                // from this list only
        }
    }
}

// Upright: the picture at the top, under the system's own strip (clock, island), and our keyboard always at the bottom.
// On its side: the picture over the whole height, the controls and figures to its left and right.
struct Playing: View {
    @EnvironmentObject var session: Session
    @State private var devices = false
    @FocusState private var typing: Bool
    @State private var text = ""
    @AppStorage("touchPad") private var pad = false       // both ways up
    @State private var panel = Panel.automatic           // on its side: the one the person chose for this program
    @State private var kind: Panel?                       // and the one the program is best with
    private func choose(_ p: Panel) { panel = p; if let k = session.program?.key { UserDefaults.standard.set(p.rawValue, forKey: "panel." + k) } }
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
        .undisturbed()
        .onAppear {
            guard let p = session.program else { return }
            panel = UserDefaults.standard.string(forKey: "panel." + p.key).flatMap(Panel.init) ?? .automatic; kind = Library.kind(p)
        }
        .sheet(isPresented: $devices) { MIDIView() }
        .background { typed }                           // outside both layouts, so turning the device keeps the keyboard
    }

    private var upright: some View {
        GeometryReader { area in
            VStack(spacing: 0) {
                screen(in: CGSize(width: area.size.width, height: max(1, area.size.height - 44 - Keyboard.least)), pad: pad)
                HStack { figures; Spacer(); midiButton; touchMode(" "); Spacer(); stop }.padding(.horizontal, 10).frame(height: 44)
                Spacer(minLength: 0)
                Keyboard().frame(maxHeight: Keyboard.most)
            }
            .frame(width: area.size.width)
        }
    }
    private var sideways: some View {
        GeometryReader { area in
            // the picture is at the top; what it leaves below, or what the person asks for, is the panel's (Panels.swift)
            let middle = CGSize(width: max(1, area.size.width - 2 * Self.column), height: max(1, area.size.height))
            let place = Panel.place(typing ? .off : panel, kind: kind, in: middle, picture: session.size ?? CGSize(width: 640, height: 480), grain: density)
            let side = place.panel == .off ? (area.size.width - place.picture.width) / 2 : Self.column
            HStack(spacing: 0) {
                column(side, area.size.height) { ForEach(Key.bar.dropLast(), id: \.name) { key($0) }; Spacer(minLength: 8); midiButton }
                VStack(spacing: 0) {
                    screen(in: place.picture, pad: pad).frame(maxWidth: .infinity)
                    Spacer(minLength: 0)
                    if place.panel != .off { PanelView(panel: place.panel, kind: kind, height: place.height, program: session.program?.key ?? "") }
                }
                .frame(width: area.size.width - 2 * side, height: area.size.height)
                column(side, area.size.height) { figures; key(Key.bar.last!); keyboard; PanelMenu(wanted: Binding(get: { panel }, set: { choose($0) }), shown: place.panel); touchMode("\n"); Spacer(minLength: 8); stop }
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
            TouchSurface(pad: pad, keys: !typing && !devices, session: session).frame(width: size.width, height: size.height)
        } else { ProgressView("Starting").frame(width: size.width, height: size.height) }
    }

    // ---- the controls
    private func key(_ k: Key) -> some View {
        Button { session.tap(k.code) } label: { Text(k.name).lineLimit(1).minimumScaleFactor(0.7).frame(minWidth: 24, minHeight: 28) }.buttonStyle(.bordered)
    }
    private var keyboard: some View {
        Button { typing.toggle() } label: { Image(systemName: "keyboard").frame(minWidth: 24, minHeight: 28) }.buttonStyle(.bordered).accessibilityLabel("Keyboard")
    }
    private var midiButton: some View {
        Button { devices = true } label: { Text("MIDI").font(.caption2).frame(minWidth: 24, minHeight: 28) }.buttonStyle(.bordered).accessibilityLabel("MIDI devices")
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

struct PrivacyView: View {
    @Environment(\.dismiss) private var dismiss
    private let text = Bundle.main.url(forResource: "PRIVACY", withExtension: "txt").flatMap { try? String(contentsOf: $0, encoding: .utf8) } ?? "The privacy policy is missing from this copy."
    var body: some View {
        Pages {
            ScrollView { PolicyText(text: text).padding() }
                .navigationTitle("Privacy").toolbar { Button("Done") { dismiss() } }
        }
    }
}

struct Notices: View {
    @Environment(\.dismiss) private var dismiss
    private let lines = (Bundle.main.url(forResource: "LICENCES", withExtension: "txt").flatMap { try? String(contentsOf: $0, encoding: .utf8) } ?? "The licences file is missing from this copy.").components(separatedBy: "\n")
    var body: some View {
        Pages {
            ScrollView { LazyVStack(alignment: .leading) { ForEach(lines.indices, id: \.self) { Text(lines[$0].isEmpty ? " " : lines[$0]) } }.font(.caption.monospaced()).padding() }
                .navigationTitle("Licences").toolbar { Button("Done") { dismiss() } }
        }
    }
}
