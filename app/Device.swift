// What the app runs on: measured on the device itself at the first start, not guessed from its name; and what follows from it.
import SwiftUI

/// How much a program is offered. Measured on one computer with one music program that mixes its sound itself (AmbieNTT 0.6.0, 2026-12-25): full sound took 107
/// of the measurement's million instructions a second, light 59; a step between (16 voices) 97, so there is none.
enum Level: String, CaseIterable, Codable {
    case full, light
    var name: String { self == .full ? "Full sound" : "Light sound" }
    var need: Double { self == .full ? 107 : 59 }
    var says: String { self == .full ? "Programs mix their sound themselves, with every effect." : "Programs use the UltraSound instead of mixing themselves, which takes about half the work; some have fewer or simpler sounds. The screen is drawn 30 times a second, and MIDI plays 32 notes at once." }
}
struct Measured: Codable, Equatable { var version: Int, processor: Double, synth: Double, heat: Int }

final class Device: ObservableObject {
    @Published private(set) var measured: Measured?
    @Published private(set) var measuring = false
    @Published var choice: Level? { didSet { UserDefaults.standard.set(choice?.rawValue, forKey: "level") } }       // nil: what fits the device
    @Published var advice: Advice?

    let model: String = { var u = utsname(); uname(&u); return withUnsafeBytes(of: &u.machine) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) } }()
    var name: String { Self.names[model] ?? "This \(UIDevice.current.model)" }

    init() {
        choice = UserDefaults.standard.string(forKey: "level").flatMap(Level.init)
        if let d = UserDefaults.standard.data(forKey: "measured"), let m = try? JSONDecoder().decode(Measured.self, from: d), m.version == Int(BENCH_VERSION) { measured = m }
        // none yet, or taken while the device was hot and slowed down: again
        if measured == nil || (measured!.heat > 1 && ProcessInfo.processInfo.thermalState.rawValue < 2) { measure() }
    }
    func measure() {
        guard !measuring else { return }
        measuring = true
        let heat = ProcessInfo.processInfo.thermalState.rawValue
        let t = Thread {
            var b = Bench()
            let good = bench_run(FileManager.default.temporaryDirectory.path, &b)
            DispatchQueue.main.async {
                self.measuring = false
                guard good else { return }
                self.measured = Measured(version: Int(BENCH_VERSION), processor: b.mips.rounded(), synth: b.synth.rounded(), heat: heat)
                UserDefaults.standard.set(try? JSONEncoder().encode(self.measured), forKey: "measured")
            }
        }
        t.qualityOfService = .userInteractive; t.stackSize = 1 << 20; t.start()
    }
    /// The part of the processor a demanding music program would take.
    func share(_ l: Level) -> Double? { measured.map { l.need / $0.processor } }
    var fits: Level { guard let s = share(.full) else { return .full }; return s <= 0.6 ? .full : .light }       // room for the busiest moments
    var level: Level { choice ?? fits }
    var verdict: String {
        guard let full = share(.full), let light = share(.light) else { return "Not measured yet" }
        return full <= 0.35 ? "Fast: plenty of room" : full <= 0.6 ? "Fast enough for everything" : light <= 0.8 ? "Runs best with light sound" : "The most demanding programs may not keep up"
    }

    // ---- what a run showed
    struct Advice: Identifiable { let id = UUID(); let text: String, action: String, act: () -> Void }
    func learn(from r: Report.Result, program p: Program, options: Options) {
        if r.finding == .trouble, level == .full { advice = Advice(text: "\(p.title) had trouble keeping up. Light sound takes about half the work.", action: "Use light sound") { self.choice = .light } }
        else if r.finding == .restless, options.speed == .full, (measured?.processor ?? 0) > 150 {       // it never rests: the speed is wasted
            advice = Advice(text: "\(p.title) never rests, so it keeps the processor busy and uses the battery. Pentium speed takes far less and usually changes nothing you hear.", action: "Use Pentium speed") { var o = options; o.speed = .pentium; o.keep(for: p) }
        }
    }
    /// Old programs time a loop to know the computer, and a fast one makes the result too large.
    func divided(_ p: Program, options: Options) {
        let slower: Speed = options.speed == .pc386 ? .pc286 : [.pc286, .xt].contains(options.speed) ? .xt : .pc386
        advice = Advice(text: "\(p.title) ended with \u{201C}Divide overflow\u{201D}. Old programs that measure the computer do that when it is faster than they expected. A slower speed often helps.", action: "Use \(slower.name) speed") { var o = options; o.speed = slower; o.keep(for: p) }
    }

    // ---- others' measurements, from bench/devices.tsv
    struct Other: Identifiable { let id: String, name: String, processor: Double }
    lazy var others: [Other] = (Bundle.main.url(forResource: "devices", withExtension: "tsv").flatMap { try? String(contentsOf: $0, encoding: .utf8) } ?? "").split(separator: "\n").filter { !$0.hasPrefix("#") }
        .compactMap { let c = $0.split(separator: "\t").map(String.init); guard c.count >= 3, let p = Double(c[1]) else { return nil }; return Other(id: c[0], name: Self.names[c[0]] ?? c[0], processor: p) }.sorted { $0.processor > $1.processor }
    private static let names: [String: String] = {
        var n: [String: String] = [:]
        for l in """
        8,1 6s|8,2 6s Plus|8,4 SE (1st generation)|9,1 7|9,3 7|9,2 7 Plus|9,4 7 Plus|10,1 8|10,4 8|10,2 8 Plus|10,5 8 Plus|10,3 X|10,6 X|11,2 XS|11,4 XS Max|11,6 XS Max|11,8 XR|12,1 11|12,3 11 Pro|12,5 11 Pro Max|12,8 SE (2nd generation)|\
        13,1 12 mini|13,2 12|13,3 12 Pro|13,4 12 Pro Max|14,4 13 mini|14,5 13|14,2 13 Pro|14,3 13 Pro Max|14,6 SE (3rd generation)|14,7 14|14,8 14 Plus|15,2 14 Pro|15,3 14 Pro Max|15,4 15|15,5 15 Plus|16,1 15 Pro|16,2 15 Pro Max|\
        17,3 16|17,4 16 Plus|17,1 16 Pro|17,2 16 Pro Max|17,5 16e
        """.split(separator: "|") { let p = l.split(separator: " ", maxSplits: 1); n["iPhone" + p[0]] = "iPhone " + p[1] }
        for l in """
        5,3 5,4 Air 2|11,3 11,4 Air (3rd generation)|13,1 13,2 Air (4th generation)|13,16 13,17 Air (5th generation)|14,8 14,9 Air 11-inch (M2)|14,10 14,11 Air 13-inch (M2)|15,3 15,4 Air 11-inch (M3)|15,5 15,6 Air 13-inch (M3)|\
        5,1 5,2 mini 4|11,1 11,2 mini (5th generation)|14,1 14,2 mini (6th generation)|16,1 16,2 mini (A17 Pro)|6,11 6,12 (5th generation)|7,5 7,6 (6th generation)|7,11 7,12 (7th generation)|11,6 11,7 (8th generation)|\
        12,1 12,2 (9th generation)|13,18 13,19 (10th generation)|15,7 15,8 (A16)|6,3 6,4 Pro 9.7-inch|7,3 7,4 Pro 10.5-inch|6,7 6,8 Pro 12.9-inch (1st generation)|7,1 7,2 Pro 12.9-inch (2nd generation)|\
        8,1 8,2 8,3 8,4 Pro 11-inch (1st generation)|8,9 8,10 Pro 11-inch (2nd generation)|13,4 13,5 13,6 13,7 Pro 11-inch (3rd generation)|14,3 14,4 Pro 11-inch (4th generation)|16,3 16,4 Pro 11-inch (M4)|\
        8,5 8,6 8,7 8,8 Pro 12.9-inch (3rd generation)|8,11 8,12 Pro 12.9-inch (4th generation)|13,8 13,9 13,10 13,11 Pro 12.9-inch (5th generation)|14,5 14,6 Pro 12.9-inch (6th generation)|16,5 16,6 Pro 13-inch (M4)
        """.split(separator: "|") {
            let words = l.split(separator: " "), codes = words.prefix { $0.contains(",") && $0.first!.isNumber }
            for c in codes { n["iPad" + c] = "iPad " + words.dropFirst(codes.count).joined(separator: " ") }
        }
        return n
    }()
}

struct DeviceView: View {
    @EnvironmentObject var device: Device
    @Environment(\.dismiss) private var dismiss
    var body: some View {
        Pages {
            Form {
                Section {
                    row("Device", device.name)
                    if device.measuring { HStack { Text("Measuring"); Spacer(); ProgressView() } }
                    else if let m = device.measured {
                        row("Result", device.verdict)
                        row("DOS processor", "\(Int(m.processor)) million instructions a second")
                        row("MIDI synthesizer", "\(Int(m.synth)) times real time")
                        if let s = device.share(device.level) { row("A demanding music program", "about \(Int(s * 100)) % of the processor") }
                    }
                    Button("Measure again") { device.measure() }.disabled(device.measuring)
                } footer: { if (device.measured?.heat ?? 0) > 1 { Text("The device was hot, which slows it down. It is measured again when it has cooled.") } }
                Section {
                    choice("Automatic (\(device.fits.name.lowercased()))", nil)
                    ForEach(Level.allCases, id: \.self) { choice($0.name, $0) }
                } header: { Text("Sound") } footer: { Text(device.level.says + " It counts from the next start of a program.") }
                if !device.others.isEmpty { Section("Other devices, measured the same way") { ForEach(device.others) { o in row(o.name, "\(Int(o.processor))") } } }
            }
            .navigationTitle("This device").navigationBarTitleDisplayMode(.inline)
            .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } } }
        }
    }
    private func row(_ a: String, _ b: String) -> some View { HStack { Text(a); Spacer(minLength: 12); Text(b).foregroundStyle(.secondary).multilineTextAlignment(.trailing) } }
    private func choice(_ name: String, _ l: Level?) -> some View {
        Button { device.choice = l } label: { HStack { Text(name).foregroundStyle(.primary); Spacer(); if device.choice == l { Image(systemName: "checkmark") } } }
            .accessibilityAddTraits(device.choice == l ? .isSelected : [])
    }
}
