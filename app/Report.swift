// A report of each run, in Documents/Reports: one plain text file, written as the program runs, so that one that ends badly leaves its part.
// It names the device's model, never its name or owner. In the Files app: On My iPhone, MIDIDOS, Reports.
import AVFoundation
import UIKit

/// What the sound thread counts. It only adds; the machine's thread reads.
struct SoundCounts { var blocks = 0, late = 0, gaps = 0, busy = 0.0, longest = 0.0, next = -1.0 }

final class Report {
    let file: URL
    private let handle: FileHandle?
    private let began = CACurrentMediaTime()
    private var told: Double, cpu = 0.0, whole = Report.process(), counts = MachineCounts(), sound = SoundCounts(), pictures = 0
    private var verdict = Verdict()
    private var hottest = 0, lastBattery: Int?, drained = 0, onBattery = 0.0, work = 0.0
    struct Result { let line: String, finding: Verdict.Finding, run: Statistics.Run }

    static let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("Reports")

    #if MIDIDOS_TESTING
    let profile: Profile
    private static let most = 4000, more = "\t" + Profile.columns, explained = Profile.explained + "\n"
    #else
    private static let most = 40, more = "", explained = ""
    #endif
    static func stamp() -> String { let f = DateFormatter(); f.locale = Locale(identifier: "en_US_POSIX"); f.dateFormat = "yyyy-MM-dd-HHmmss"; return f.string(from: Date()) }
    /// What it runs on.
    static func about(measured: Measured?, level: Level) -> String {
        var u = utsname(); uname(&u)
        let model = withUnsafeBytes(of: &u.machine) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
        let build = Bundle.main.url(forResource: "BUILD", withExtension: "txt").flatMap { try? String(contentsOf: $0, encoding: .utf8) }?.trimmingCharacters(in: .whitespacesAndNewlines) ?? "unknown"
        let info = ProcessInfo.processInfo
        #if DEBUG
        let kind = "debug"
        #else
        let kind = "release"
        #endif
        #if MIDIDOS_TESTING
        let unit = "\nunit=\(Profile.unit)"
        #else
        let unit = ""
        #endif
        return """
        mididos_report=1
        build=\(build) \(kind)
        device=\(model)\(unit)
        system=\(UIDevice.current.systemName) \(UIDevice.current.systemVersion)
        cores=\(info.activeProcessorCount) memory_mb=\(info.physicalMemory >> 20) low_power=\(info.isLowPowerModeEnabled ? 1 : 0)
        level=\(level.rawValue)\(measured.map { "\nbench=\($0.version) processor=\(Int($0.processor)) synth=\(Int($0.synth)) heat=\($0.heat)" } ?? "")

        """
    }

    /// `trying`: lines of the testing build, on what the run is for.
    init?(program: String, options: Options, midi: String, keyboards: Int, measured: Measured?, level: Level, trying: String = "") {                            // on the main thread
        told = began
        file = Self.folder.appendingPathComponent("\(Self.stamp())-\((program as NSString).deletingPathExtension).txt")
        do { try FileManager.default.createDirectory(at: Self.folder, withIntermediateDirectories: true) } catch { return nil }
        Self.tidy()
        guard FileManager.default.createFile(atPath: file.path, contents: nil), let h = try? FileHandle(forWritingTo: file) else { return nil }
        handle = h
        UIDevice.current.isBatteryMonitoringEnabled = true
        #if MIDIDOS_TESTING
        profile = Profile(program)
        #endif
        let s = AVAudioSession.sharedInstance()
        write(Self.about(measured: measured, level: level) + """
        program=\(program) options=\(options.arguments.isEmpty ? 0 : 1) speed=\(options.speed.rawValue) vesa=\(options.noVesa ? 0 : 1)
        \(trying)midi_out=\(midi) midi_keyboards=\(keyboards)
        sound_out=\(s.currentRoute.outputs.map(\.portType.rawValue).joined(separator: ",")) rate=\(Int(s.sampleRate)) block_ms=\(String(format: "%.1f", s.ioBufferDuration * 1000)) latency_ms=\(String(format: "%.1f", s.outputLatency * 1000))
        # load: the machine's thread, of one core. halted and waited: its rests. sound: the sound thread, of one core. late: blocks that took longer than they last.
        # app: every thread of the app together, of one core. power: 1 on battery, 2 charging, 3 full (charging warms a device by itself).
        # gaps: blocks the system skipped. heat: 0 nominal, 1 fair, 2 serious, 3 critical.
        \(Self.explained)second\tload\tmips\thalted\twaited\tpictures\tsound\tsound_longest_ms\tlate\tgaps\theat\tbattery\tapp\tpower\tbrightness\(Self.more)

        """)
    }
    private static func process() -> Double {
        var r = rusage(); getrusage(RUSAGE_SELF, &r)
        return Double(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + Double(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6
    }
    private func write(_ s: String) { try? handle?.write(contentsOf: Data(s.utf8)) }
    private static func tidy() {                        // the newest 40 are kept; in the testing build, all of many days
        let all = ((try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []).filter { $0.hasSuffix(".txt") }.sorted()
        for old in all.dropLast(Self.most - 1) { try? FileManager.default.removeItem(at: folder.appendingPathComponent(old)) }
    }
    /// Once a second, on the machine's thread. Gives the load in percent.
    func second(cpu now_cpu: Double, counts c: MachineCounts, pictures p: Int, sound s: UnsafeMutablePointer<SoundCounts>) -> Int {
        let now = CACurrentMediaTime(), t = max(now - told, 0.001), a = s.pointee
        s.pointee.longest = 0
        let all = Self.process()
        let load = Int((now_cpu - cpu) / t * 100)
        func share(_ x: Int64, _ y: Int64) -> Int { Int(Double(x - y) / 1e4 / t) }
        let mips = Int(Double(c.instructions - counts.instructions) / 1e6 / t), sounding = Int((a.busy - sound.busy) / t * 100), app = Int((all - whole) / t * 100)
        let d = UIDevice.current, battery = Int(d.batteryLevel * 100), bright = Int(UIScreen.main.brightness * 100)
        var row: [Int] = [Int(now - began), load, mips, share(c.halted_us, counts.halted_us), share(c.waited_us, counts.waited_us), p - pictures, sounding]
        let first = row.map(String.init).joined(separator: "\t"), longest = String(format: "%.2f", a.longest * 1000)
        row = [a.late - sound.late, a.gaps - sound.gaps, ProcessInfo.processInfo.thermalState.rawValue, battery, app, d.batteryState.rawValue, bright]
        #if MIDIDOS_TESTING
        let (columns, notes) = profile.second(c, over: t), extra = "\t" + columns
        write(notes.map { "# \(Int(now - began)) s: \($0)\n" }.joined())
        #else
        let extra = ""
        #endif
        write(first + "\t" + longest + "\t" + row.map(String.init).joined(separator: "\t") + extra + "\n")
        verdict.add(.init(load: load, rested: share(c.halted_us, counts.halted_us) + share(c.waited_us, counts.waited_us), sound: sounding, lost: a.late - sound.late + a.gaps - sound.gaps))
        hottest = max(hottest, ProcessInfo.processInfo.thermalState.rawValue); work += Double(c.instructions - counts.instructions) / 1e6
        if d.batteryState == .unplugged, battery >= 0 { onBattery += t; if let b = lastBattery, b > battery { drained += b - battery }; lastBattery = battery } else { lastBattery = nil }
        told = now; cpu = now_cpu; whole = all; counts = c; pictures = p; sound = a
        return load
    }
    func end(code: Int32, stopped: Bool, sound s: SoundCounts, ending: String = "") -> Result {
        let ran = CACurrentMediaTime() - began, line = "\(Int(ran)) s, load \(verdict.load) % (highest \(verdict.highest) %), sound late \(s.late), gaps \(s.gaps), " + (stopped ? "stopped" : "exit code \(code)")
        #if MIDIDOS_TESTING
        write(Notes.shared.take().map { "# at the end: \($0)\n" }.joined() + profile.end() + ending)
        #endif
        write("strained=\(verdict.strained) finding=\(verdict.finding)\nend=\(line)\n"); try? handle?.close()
        return Result(line: line, finding: verdict.finding, run: Statistics.Run(seconds: ran, load: verdict.load, highest: verdict.highest, mips: Int(work / max(1, ran)), strained: verdict.strained, heat: hottest, batteryUsed: drained, batterySeconds: onBattery))
    }
}
