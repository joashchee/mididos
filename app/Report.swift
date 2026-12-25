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
    private var told: Double, cpu = 0.0, counts = MachineCounts(), sound = SoundCounts(), pictures = 0
    private var loads: [Int] = []

    static let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("Reports")

    init?(program: String) {                            // on the main thread
        told = began
        let stamp = DateFormatter(); stamp.locale = Locale(identifier: "en_US_POSIX"); stamp.dateFormat = "yyyy-MM-dd-HHmmss"
        file = Self.folder.appendingPathComponent("\(stamp.string(from: Date()))-\((program as NSString).deletingPathExtension).txt")
        do { try FileManager.default.createDirectory(at: Self.folder, withIntermediateDirectories: true) } catch { return nil }
        Self.tidy()
        guard FileManager.default.createFile(atPath: file.path, contents: nil), let h = try? FileHandle(forWritingTo: file) else { return nil }
        handle = h
        UIDevice.current.isBatteryMonitoringEnabled = true
        var u = utsname(); uname(&u)
        let model = withUnsafeBytes(of: &u.machine) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
        let build = Bundle.main.url(forResource: "BUILD", withExtension: "txt").flatMap { try? String(contentsOf: $0, encoding: .utf8) }?.trimmingCharacters(in: .whitespacesAndNewlines) ?? "unknown"
        let s = AVAudioSession.sharedInstance(), info = ProcessInfo.processInfo
        #if DEBUG
        let kind = "debug"
        #else
        let kind = "release"
        #endif
        write("""
        mididos_report=1
        build=\(build) \(kind)
        device=\(model)
        system=\(UIDevice.current.systemName) \(UIDevice.current.systemVersion)
        cores=\(info.activeProcessorCount) memory_mb=\(info.physicalMemory >> 20) low_power=\(info.isLowPowerModeEnabled ? 1 : 0)
        program=\(program)
        sound_out=\(s.currentRoute.outputs.map(\.portType.rawValue).joined(separator: ",")) rate=\(Int(s.sampleRate)) block_ms=\(String(format: "%.1f", s.ioBufferDuration * 1000)) latency_ms=\(String(format: "%.1f", s.outputLatency * 1000))
        # load: the machine's thread, of one core. halted and waited: its rests. sound: the sound thread, of one core. late: blocks that took longer than they last.
        # gaps: blocks the system skipped. heat: 0 nominal, 1 fair, 2 serious, 3 critical.
        second\tload\tmips\thalted\twaited\tpictures\tsound\tsound_longest_ms\tlate\tgaps\theat\tbattery

        """)
    }
    private func write(_ s: String) { try? handle?.write(contentsOf: Data(s.utf8)) }
    private static func tidy() {                        // the newest 40 are kept
        let all = ((try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []).filter { $0.hasSuffix(".txt") }.sorted()
        for old in all.dropLast(39) { try? FileManager.default.removeItem(at: folder.appendingPathComponent(old)) }
    }
    /// Once a second, on the machine's thread. Gives the load in percent.
    func second(cpu now_cpu: Double, counts c: MachineCounts, pictures p: Int, sound s: UnsafeMutablePointer<SoundCounts>) -> Int {
        let now = CACurrentMediaTime(), t = max(now - told, 0.001), a = s.pointee
        s.pointee.longest = 0
        let load = Int((now_cpu - cpu) / t * 100)
        func share(_ x: Int64, _ y: Int64) -> Int { Int(Double(x - y) / 1e4 / t) }
        write([String(Int(now - began)), String(load), String(Int(Double(c.instructions - counts.instructions) / 1e6 / t)), String(share(c.halted_us, counts.halted_us)),
               String(share(c.waited_us, counts.waited_us)), String(p - pictures), String(Int((a.busy - sound.busy) / t * 100)), String(format: "%.2f", a.longest * 1000), String(a.late - sound.late),
               String(a.gaps - sound.gaps), String(ProcessInfo.processInfo.thermalState.rawValue), String(Int(UIDevice.current.batteryLevel * 100))].joined(separator: "\t") + "\n")
        told = now; cpu = now_cpu; counts = c; pictures = p; sound = a; loads.append(load)
        return load
    }
    func end(code: Int32, stopped: Bool, sound s: SoundCounts) -> String {
        let sorted = loads.dropFirst(3).sorted(), middle = sorted.isEmpty ? 0 : sorted[sorted.count / 2], high = sorted.last ?? 0
        let line = "\(Int(CACurrentMediaTime() - began)) s, load \(middle) % (highest \(high) %), sound late \(s.late), gaps \(s.gaps), " + (stopped ? "stopped" : "exit code \(code)")
        write("end=\(line)\n"); try? handle?.close()
        return line
    }
}
