// What the testing build measures of every run beyond the app's own report, in more columns of the same file, and beside it a picture of the screen at the end.
// In any other build this file is empty.
#if MIDIDOS_TESTING
import AVFoundation
import MetricKit
import os
import UIKit

/// The sound thread's: it only adds.
struct SoundDetail {
    var peak: Int32 = 0, silent = 0, loud = 0          // since it was read last: the highest sample; blocks with nothing in them, and with something
    static let steps = 32                               // how long blocks took, in twentieths of the time they last; the last is for all that took longer
}
/// Lines from anywhere, for the report: the engine's own messages, the system's news.
final class Notes {
    static let shared = Notes()
    private let lock = NSLock(); private var lines: [String] = [], left = 400
    func add(_ s: String) { lock.lock(); if left > 0 { left -= 1; lines.append(s.replacingOccurrences(of: "\n", with: " ")) }; lock.unlock() }
    func take() -> [String] { lock.lock(); defer { lines = []; lock.unlock() }; return lines }
    func begin() { lock.lock(); lines = []; left = 400; lock.unlock() }
}

final class Profile {
    static let columns = "memory_mb\tmemory_left_mb\ttraps\tinterrupts\tslice_longest_ms\tpicture_ms\tpicture_longest_ms\tmain\tthreads\tpeak\tsilent\tenergy_mw\tclock_mhz"
    static let explained = """
    # memory: what the system counts as the app's, and what it would still give. traps: calls of the BIOS and DOS. slice_longest: the longest the machine ran or rested without a look at keys and the screen.
    # picture: the time spent on making pictures. main: the main thread, of one core. peak: the loudest sample, 32767 at most. silent: percent of the sound blocks with nothing in them.
    # energy_mw: what the system counts as the app's, -1 where it does not say (before iOS 16). clock: the mean of the cores it ran on: at a low one the same work is a higher load.
    """
    /// A number of this copy of the app, made up at its first start: it tells two devices of the same model apart and says nothing else.
    static let unit: String = {
        if let u = UserDefaults.standard.string(forKey: "unit") { return u }
        let u = String(format: "%04x", Int.random(in: 0..<65536)); UserDefaults.standard.set(u, forKey: "unit"); return u
    }()
    // one machine runs at a time, so one of each does; the sound thread may write a moment longer than a run lasts
    static let detail = UnsafeMutablePointer<SoundDetail>.allocate(capacity: 1), took = UnsafeMutablePointer<Int32>.allocate(capacity: SoundDetail.steps)
    private var detail: UnsafeMutablePointer<SoundDetail> { Self.detail }
    private var took: UnsafeMutablePointer<Int32> { Self.took }
    private var watching: [NSObjectProtocol] = [], counts = MachineCounts(), was = SoundDetail(), mainTime = Profile.mainThread()
    private var longest = 0.0, drawing = 0.0, drawingLongest = 0.0, memory = 0
    private var slices = [Int](repeating: 0, count: 6)       // up to 2, 5, 10, 20, 50 ms, and longer
    private let log = OSLog(subsystem: "com.scorelessmusic.mididos", category: .pointsOfInterest), sign: OSSignpostID

    init(_ program: String) {                                  // on the main thread
        Self.detail.initialize(to: SoundDetail()); Self.took.initialize(repeating: 0, count: SoundDetail.steps); sign = OSSignpostID(log: log)
        os_signpost(.begin, log: log, name: "program", signpostID: sign, "%{public}s", program)          // seen in Instruments
        func watch(_ n: Notification.Name, _ say: @escaping (Notification) -> String) { watching.append(NotificationCenter.default.addObserver(forName: n, object: nil, queue: .main) { Notes.shared.add(say($0)) }) }
        watch(ProcessInfo.thermalStateDidChangeNotification) { _ in "heat \(ProcessInfo.processInfo.thermalState.rawValue)" }
        watch(.NSProcessInfoPowerStateDidChange) { _ in "low power \(ProcessInfo.processInfo.isLowPowerModeEnabled ? 1 : 0)" }
        watch(UIApplication.didReceiveMemoryWarningNotification) { _ in "memory warning" }
        watch(UIApplication.didEnterBackgroundNotification) { _ in "background" }
        watch(UIApplication.willEnterForegroundNotification) { _ in "foreground" }
        watch(AVAudioSession.routeChangeNotification) { _ in "sound goes to " + AVAudioSession.sharedInstance().currentRoute.outputs.map(\.portType.rawValue).joined(separator: ",") }
        watch(AVAudioSession.interruptionNotification) { _ in "sound interrupted" }
    }
    func slice(_ s: Double) { longest = max(longest, s); let ms = s * 1000; slices[ms <= 2 ? 0 : ms <= 5 ? 1 : ms <= 10 ? 2 : ms <= 20 ? 3 : ms <= 50 ? 4 : 5] += 1 }
    func picture(_ s: Double) { drawing += s; drawingLongest = max(drawingLongest, s) }

    /// The sound thread: one block, and how long it took of the time it lasts.
    static func block(_ d: UnsafeMutablePointer<SoundDetail>, _ took: UnsafeMutablePointer<Int32>, peak: Int32, share: Double) {
        if peak > d.pointee.peak { d.pointee.peak = peak }
        if peak == 0 { d.pointee.silent += 1 } else { d.pointee.loud += 1 }
        took[min(SoundDetail.steps - 1, max(0, Int(share * 20)))] += 1
    }
    /// Once a second, on the machine's thread: its columns, and the lines that came.
    func second(_ c: MachineCounts, over t: Double) -> (columns: String, notes: [String]) {
        let d = detail.pointee; detail.pointee.peak = 0
        let (used, left) = Self.memory(); memory = max(memory, used)
        let main = Self.mainThread(), silent = d.silent - was.silent, all = silent + d.loud - was.loud
        let row = ["\(used)", "\(left)", "\(Int(Double(c.traps - counts.traps) / t))", "\(Int(Double(c.interrupts - counts.interrupts) / t))", String(format: "%.1f", longest * 1000), String(format: "%.1f", drawing * 1000),
                   String(format: "%.1f", drawingLongest * 1000), "\(Int((main - mainTime) / t * 100))", "\(Self.threads())", "\(d.peak)", "\(all > 0 ? silent * 100 / all : 100)"] + spent(t)
        counts = c; was = d; mainTime = main; longest = 0; drawing = 0; drawingLongest = 0
        return (row.joined(separator: "\t"), Notes.shared.take())
    }
    /// After the last second: what the whole run came to.
    func end() -> String {
        watching.forEach(NotificationCenter.default.removeObserver); watching = []
        os_signpost(.end, log: log, name: "program", signpostID: sign)
        let blocks = (0..<SoundDetail.steps).map { Int(took[$0]) }, n = blocks.reduce(0, +)
        func at(_ share: Double) -> Int { var sum = 0; for (i, b) in blocks.enumerated() { sum += b; if Double(sum) >= share * Double(n) { return (i + 1) * 5 } }; return 0 }
        return "sound_blocks=\(n) took_50=\(at(0.5)) took_95=\(at(0.95)) took_99=\(at(0.99)) took_999=\(at(0.999))\nslices_2ms=\(slices[0]) slices_5ms=\(slices[1]) slices_10ms=\(slices[2]) slices_20ms=\(slices[3]) slices_50ms=\(slices[4]) slices_longer=\(slices[5])\nmemory_most_mb=\(memory)\n"
    }
    /// The screen as it is, on the machine's thread.
    static func save(_ m: OpaquePointer, beside file: URL) {
        var w: Int32 = 0, h: Int32 = 0
        guard let p = machine_picture(m, &w, &h), w > 0, h > 0 else { return }
        var plain = [UInt32](repeating: 0, count: Int(w) * Int(h))
        for y in 0..<Int(h) { for x in 0..<Int(w) { plain[y * Int(w) + x] = p[y * Int(MACHINE_W) + x] } }
        let info = CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue), data = plain.withUnsafeBytes { Data($0) }
        guard let from = CGDataProvider(data: data as CFData), let i = CGImage(width: Int(w), height: Int(h), bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: Int(w) * 4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: info, provider: from, decode: nil, shouldInterpolate: false, intent: .defaultIntent) else { return }
        try? UIImage(cgImage: i).pngData()?.write(to: file.deletingPathExtension().appendingPathExtension("png"))
    }

    private var billed: (nj: UInt64, cycles: UInt64, time: UInt64)?
    /// The energy, and the clock, since the last second.
    private func spent(_ t: Double) -> [String] {
        guard let now = Self.energy() else { return ["-1", "-1"] }
        defer { billed = now }
        guard let was = billed, now.time > was.time else { return ["-1", "-1"] }
        var b = mach_timebase_info_data_t(); mach_timebase_info(&b)
        let ns = Double(now.time - was.time) * Double(b.numer) / Double(b.denom)
        return [now.nj > 0 ? "\(Int(Double(now.nj - was.nj) / t / 1e6))" : "-1", "\(Int(Double(now.cycles - was.cycles) / ns * 1000))"]
    }
    /// proc_pid_rusage is not in the device's headers: the testing build alone may ask for it by name.
    private static let ask: (@convention(c) (Int32, Int32, UnsafeMutableRawPointer) -> Int32)? = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "proc_pid_rusage").map { unsafeBitCast($0, to: (@convention(c) (Int32, Int32, UnsafeMutableRawPointer) -> Int32).self) }
    private static func energy() -> (nj: UInt64, cycles: UInt64, time: UInt64)? {
        var r = rusage_info_v6(); let size = MemoryLayout<rusage_info_v6>.size; memset(&r, 0, size)
        guard let ask else { return nil }
        if ask(getpid(), 6, &r) == 0 { return (r.ri_energy_nj, r.ri_cycles, r.ri_user_time + r.ri_system_time) }
        return ask(getpid(), 4, &r) == 0 ? (0, r.ri_cycles, r.ri_user_time + r.ri_system_time) : nil          // the first fields are the same
    }

    // ---- what the system says of the app
    static func memory() -> (used: Int, left: Int) {
        var info = task_vm_info_data_t(), n = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<natural_t>.size)
        let good = withUnsafeMutablePointer(to: &info) { $0.withMemoryRebound(to: integer_t.self, capacity: Int(n)) { task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &n) } }
        return (good == KERN_SUCCESS ? Int(info.phys_footprint >> 20) : 0, Int(os_proc_available_memory() >> 20))
    }
    private static let main: thread_act_t = { pthread_mach_thread_np(pthread_self()) }()            // asked first by init, on the main thread
    private static func mainThread() -> Double {
        var i = thread_basic_info_data_t(), n = mach_msg_type_number_t(MemoryLayout<thread_basic_info_data_t>.size / MemoryLayout<natural_t>.size)
        let good = withUnsafeMutablePointer(to: &i) { $0.withMemoryRebound(to: integer_t.self, capacity: Int(n)) { thread_info(main, thread_flavor_t(THREAD_BASIC_INFO), $0, &n) } }
        return good == KERN_SUCCESS ? Double(i.user_time.seconds + i.system_time.seconds) + Double(i.user_time.microseconds + i.system_time.microseconds) / 1e6 : 0
    }
    private static func threads() -> Int {
        var list: thread_act_array_t?, n = mach_msg_type_number_t(0)
        guard task_threads(mach_task_self_, &list, &n) == KERN_SUCCESS, let list else { return 0 }
        for i in 0..<Int(n) { mach_port_deallocate(mach_task_self_, list[i]) }
        vm_deallocate(mach_task_self_, vm_address_t(UInt(bitPattern: list)), vm_size_t(Int(n) * MemoryLayout<thread_act_t>.stride))
        return Int(n)
    }
}

/// Apple's own daily figures of the app, and its reports of crashes and hangs. They come at a later start and go beside the reports.
final class Metrics: NSObject, MXMetricManagerSubscriber {
    static let shared = Metrics()
    func begin() { MXMetricManager.shared.add(self) }
    private func keep(_ d: Data, _ kind: String) {
        try? FileManager.default.createDirectory(at: Report.folder, withIntermediateDirectories: true)
        try? d.write(to: Report.folder.appendingPathComponent("\(Report.stamp())-\(kind)-\(UUID().uuidString.prefix(4)).json"))
    }
    func didReceive(_ all: [MXMetricPayload]) { all.forEach { keep($0.jsonRepresentation(), "METRICS") } }
    func didReceive(_ all: [MXDiagnosticPayload]) { all.forEach { keep($0.jsonRepresentation(), "DIAGNOSTICS") } }
}
#endif
