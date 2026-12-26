// The testing build's own part of the screen: every program run by itself for figures, the device measured in parts and for long, what the person heard, and all
// reports sent off together. In any other build this file is empty.
#if MIDIDOS_TESTING
import SwiftUI

/// A run without a person: what with, for how long, and the keys pressed meanwhile.
struct Attempt { let options: Options, seconds: Double, keys: [KeyScript.Press], label: String }

/// Goes through a plan, one program after another. The main thread's.
@MainActor final class Suite: ObservableObject {
    @Published private(set) var plan: Plan? { didSet { keep() } }
    @Published private(set) var active = false
    @Published private(set) var says = ""
    weak var session: Session? { didSet { session?.attempted = { [weak self] by in self?.ended(byPerson: by) } } }
    weak var library: Library?
    private static let file = Report.folder.appendingPathComponent("PLAN.json")
    private var cooled = 0, making = false             // making: a program is being unpacked for its run
    /// The C: of a run by itself: the program alone, unpacked anew each time. A program keeps what it was told the last time, and then the same keys do something else;
    /// and what a person made on the real C: is left alone.
    nonisolated private static let fresh = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("Fresh")
    nonisolated private static func unpacked(_ t: Trial) throws -> Program {
        let c = fresh.appendingPathComponent("C"); try? FileManager.default.removeItem(at: fresh); try FileManager.default.createDirectory(at: c, withIntermediateDirectories: true)
        guard let home = Trial.home else { throw Unpacker.Problem("There are no programs to try.") }
        let u = try Unpacker(c: c, work: fresh.appendingPathComponent("work")).unpack(Data(contentsOf: home.appendingPathComponent(t.folder + ".zip")), name: t.folder + ".zip", taken: .replace)
        guard u.programs.contains(t.program) else { throw Unpacker.Problem("\(t.program) is not there.") }
        return Program(title: t.title, plain: t.title, path: "C:\\\(u.folder)\\\(t.program)", drive: c.path, folder: c.appendingPathComponent(u.folder).path)
    }

    init() {
        if let d = try? Data(contentsOf: Self.file), var p = try? JSONDecoder().decode(Plan.self, from: d), p.now != nil, p.runs.allSatisfy({ $0.trial < Trial.all.count }) {
            if p.began { log(p, "the app was ended in this run") }
            p.resume(); plan = p.now == nil ? nil : p
        }
        Metrics.shared.begin()
    }
    private func keep() {
        guard let plan else { try? FileManager.default.removeItem(at: Self.file); return }
        try? FileManager.default.createDirectory(at: Report.folder, withIntermediateDirectories: true); try? JSONEncoder().encode(plan).write(to: Self.file, options: .atomic)
    }
    /// What became of each run, in a file of its own.
    private func log(_ p: Plan, _ what: String) {
        guard let r = p.now else { return }
        let f = Report.folder.appendingPathComponent("\(p.id)-SUITE.txt"), line = Data("run=\(p.next + 1)/\(p.runs.count) folder=\(Trial.all[r.trial].folder) speed=\(r.speed) \(what)\n".utf8)
        if let h = try? FileHandle(forWritingTo: f) { _ = try? h.seekToEnd(); try? h.write(contentsOf: line); try? h.close() } else { try? line.write(to: f) }
    }
    func begin(_ kind: Plan.Kind) { plan = Plan(id: Report.stamp(), kind: kind, trials: Trial.all); go() }
    func go() { guard plan != nil, !active else { return }; active = true; cooled = 0; step() }
    func pause() { active = false; if session?.running != true, !making { try? FileManager.default.removeItem(at: Self.fresh) }; says = ""; session?.attempt = nil; UIApplication.shared.isIdleTimerDisabled = false }
    func drop() { pause(); plan = nil }
    private func step() {
        guard active, let session, let library, let p = plan else { return }
        guard let run = p.now else { let n = p.runs.count; pause(); plan = nil; library.done = "All \(n) runs are done. Send the reports to your Mac, or leave them for scripts/pull-reports.sh."; return }
        UIApplication.shared.isIdleTimerDisabled = true
        if session.running || library.working != nil || making { again(2); return }
        let t = Trial.all[run.trial]
        // a hot device is slowed down by the system: its figures would be the heat's, not the program's
        if ProcessInfo.processInfo.thermalState.rawValue >= 2, cooled < 600 { cooled += 5; says = "Cooling before \(t.title) (\(cooled) s)"; again(5); return }
        says = "\(p.next + 1) of \(p.runs.count): \(t.title)"
        making = true
        DispatchQueue.global(qos: .userInitiated).async {
            let made = Result { try Self.unpacked(t) }
            DispatchQueue.main.async { [weak self] in self?.making = false; self?.start(made, t, run) }
        }
    }
    private func start(_ made: Result<Program, Error>, _ t: Trial, _ run: Plan.Run) {
        guard active, let session, let p = plan, p.now == run, !session.running else { return }       // paused meanwhile
        let program: Program
        switch made { case .success(let it): program = it; case .failure(let e): log(p, "could not be unpacked: \(e.localizedDescription)"); plan?.done(); again(0.1); return }
        plan?.start()
        session.attempt = Attempt(options: Options(arguments: t.arguments, speed: Speed(rawValue: run.speed) ?? .full), seconds: Plan.seconds, keys: KeyScript.read(t.keys),
                                  label: "suite=\(p.id) run=\(p.next + 1)/\(p.runs.count) own_speed=\(t.speed.isEmpty ? "full" : t.speed) cooled=\(cooled) fresh=1")
        cooled = 0
        session.start(program)
        if !session.running { log(p, "did not start: \(session.problem ?? "")"); session.problem = nil; plan?.done(); again(1) }
    }
    private func again(_ s: Double) { DispatchQueue.main.asyncAfter(deadline: .now() + s) { [weak self] in self?.step() } }
    private func ended(byPerson: Bool) {
        guard active, let p = plan else { return }
        log(p, session?.lastRun ?? "")
        // Stop pressed: it rests here, and this run is done again
        if byPerson { var q = p; q.began = false; plan = q; pause(); return }
        plan?.done(); again(2)
    }
}

/// The device: each kind of work, then ninety seconds of full work, for what heat does to it. A report of its own.
final class Endurance: ObservableObject {
    @Published private(set) var says: String?
    private var stop = false
    static let seconds = 90
    func cancel() { stop = true }
    func begin(_ device: Device) {
        guard says == nil else { return }
        says = "Measuring each kind of work"; stop = false; UIApplication.shared.isIdleTimerDisabled = true; UIDevice.current.isBatteryMonitoringEnabled = true
        let file = Report.folder.appendingPathComponent("\(Report.stamp())-DEVICE.txt"), about = Report.about(measured: device.measured, level: device.level)
        let t = Thread {
            let folder = FileManager.default.temporaryDirectory.path; var text = about + "kind=device\n"
            for i in 0..<Int32(BENCH_PARTS) { text += "part_\(Self.name(i))=\(String(format: "%.1f", bench_part(folder, i)))\n" }
            text += "# seconds of full work on one core. mips: of a second of processor time; real: of a second on the clock\nsecond\tmips\treal\theat\tbattery\n"
            final class Run { var rows = "", me: Endurance; init(_ e: Endurance) { me = e } }
            let run = Run(self)
            _ = bench_long(folder, Int32(Self.seconds), { user, second, mips, real in
                let r = Unmanaged<Run>.fromOpaque(user!).takeUnretainedValue()
                r.rows += "\(second)\t\(Int(mips))\t\(Int(real))\t\(ProcessInfo.processInfo.thermalState.rawValue)\t\(Int(UIDevice.current.batteryLevel * 100))\n"
                DispatchQueue.main.async { if r.me.says != nil { r.me.says = "Full work: \(second) of \(Endurance.seconds) s, \(Int(mips)) million instructions" } }
                return !r.me.stop
            }, Unmanaged.passUnretained(run).toOpaque())
            text += run.rows + (self.stop ? "end=stopped\n" : "end=done\n")
            try? FileManager.default.createDirectory(at: Report.folder, withIntermediateDirectories: true); try? text.write(to: file, atomically: true, encoding: .utf8)
            DispatchQueue.main.async { self.says = nil; UIApplication.shared.isIdleTimerDisabled = false }
        }
        t.qualityOfService = .userInteractive; t.stackSize = 1 << 20; t.start()
    }
    private static func name(_ i: Int32) -> String { withUnsafeBytes(of: bench_part_names) { $0.bindMemory(to: UnsafePointer<CChar>?.self)[Int(i)].map { String(cString: $0) } ?? "\(i)" } }
}

/// What the person heard and saw, written under the report of the run.
enum Heard: String, CaseIterable {
    case good, sound, picture, slow, fast, input, fails, unsure
    var name: String {
        switch self { case .good: return "All good"; case .sound: return "Sound broke up or was wrong"; case .picture: return "Picture was wrong"; case .slow: return "Too slow"; case .fast: return "Too fast"
        case .input: return "Keys, mouse or MIDI trouble"; case .fails: return "Did not work"; case .unsure: return "Cannot say" }
    }
    static func write(_ all: Set<Heard>, _ note: String, to file: URL) {
        guard let h = try? FileHandle(forWritingTo: file) else { return }
        let words = note.replacingOccurrences(of: "\n", with: " ").trimmingCharacters(in: .whitespaces)
        _ = try? h.seekToEnd(); try? h.write(contentsOf: Data(("heard=" + allCases.filter(all.contains).map(\.rawValue).joined(separator: ",") + "\n" + (words.isEmpty ? "" : "note=\(words)\n")).utf8)); try? h.close()
    }
}
struct HeardView: View {
    let file: URL, title: String, done: () -> Void
    @State private var chosen: Set<Heard> = []
    @State private var note = ""
    var body: some View {
        Pages {
            Form {
                Section { ForEach(Heard.allCases, id: \.self) { h in
                    Button { if h == .good || h == .unsure { chosen = [h] } else { chosen.subtract([.good, .unsure]); if chosen.remove(h) == nil { chosen.insert(h) } } } label: {
                        HStack { Text(h.name).foregroundStyle(.primary); Spacer(); if chosen.contains(h) { Image(systemName: "checkmark") } } }
                        .accessibilityAddTraits(chosen.contains(h) ? .isSelected : [])
                } } header: { Text("How was \(title)?") } footer: { Text("It goes into this run's report. The speed that is best on this device is judged by it.") }
                Section("Note (optional)") { TextField("What you noticed", text: $note) }
            }
            .navigationTitle("This run").navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("Skip") { done() } }
                ToolbarItem(placement: .confirmationAction) { Button("Save") { Heard.write(chosen, note, to: file); done() }.disabled(chosen.isEmpty && note.isEmpty) }
            }
        }
    }
}

struct TestingSection: View {
    @EnvironmentObject var suite: Suite
    @EnvironmentObject var endurance: Endurance
    @EnvironmentObject var device: Device
    @State private var zip: Zip?
    @State private var problem: String?
    struct Zip: Identifiable { let url: URL; var id: String { url.path } }
    var body: some View {
        Section {
            if suite.active {
                HStack { ProgressView(); Text(suite.says) }
                Button("Pause") { suite.pause() }
            } else if let p = suite.plan {
                Button("Go on with the runs (\(p.runs.count - p.next) left, about \(p.left) min)") { suite.go() }
                Button("Give up these runs", role: .destructive) { suite.drop() }
            } else {
                ForEach(Plan.Kind.allCases, id: \.self) { k in
                    Button(k == .once ? "Run every program (about \(Plan(id: "", kind: k, trials: Trial.all).minutes) min)" : "Every program at four speeds (about \(Plan(id: "", kind: k, trials: Trial.all).minutes) min)") { suite.begin(k) }
                }
            }
            if let s = endurance.says { HStack { ProgressView(); Text(s) }; Button("Stop") { endurance.cancel() } }
            else { Button("Measure the device, with heat (2 min)") { endurance.begin(device) }.disabled(suite.active) }
            Button("Share all reports") { share() }.disabled(suite.active)
            if let problem { Text(problem).foregroundStyle(.red) }
        } header: { Text("Testing \u{00B7} \(device.name) \u{00B7} \(Profile.unit)") } footer: {
            Text("Runs go by themselves, 25 seconds each: leave the device with MIDIDOS Test in front, on its battery if it lasts, and not in Low Power Mode. Some programs ask for the microphone once.")
        }
        .disabled(device.measuring)
        .sheet(item: $zip) { Sending(url: $0.url) }
    }
    private func share() {
        problem = nil; var failed: NSError?; let to = FileManager.default.temporaryDirectory.appendingPathComponent("MIDIDOS-reports-\(device.model.replacingOccurrences(of: ",", with: "_"))-\(Profile.unit).zip")
        NSFileCoordinator().coordinate(readingItemAt: Report.folder, options: .forUploading, error: &failed) { made in
            try? FileManager.default.removeItem(at: to)
            do { try FileManager.default.copyItem(at: made, to: to); zip = Zip(url: to) } catch { problem = error.localizedDescription }
        }
        if let failed { problem = failed.localizedDescription }
    }
    private struct Sending: UIViewControllerRepresentable {
        let url: URL
        func makeUIViewController(context: Context) -> UIActivityViewController { UIActivityViewController(activityItems: [url], applicationActivities: nil) }
        func updateUIViewController(_ v: UIActivityViewController, context: Context) {}
    }
}
#endif
