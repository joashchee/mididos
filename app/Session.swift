// One machine at a time: it runs on its own thread, its sound is pulled by the system's sound thread, its picture is taken 60 times a second.
import AVFoundation
import SwiftUI

/// What the machine's C calls are given: they come on its thread.
private final class Calls {
    let wire: MIDIWire?; weak var session: Session?
    init(_ wire: MIDIWire?, _ session: Session) { self.wire = wire; self.session = session }
}

final class Session: ObservableObject {
    @Published private(set) var running = false
    @Published private(set) var size: CGSize?              // the picture's; nil until there is one
    let display = Display()
    @Published private(set) var load = ""
    @Published private(set) var lastRun: String?
    @Published var problem: String?

    private var machine: OpaquePointer?
    private var engine: AVAudioEngine?
    private let ear = SoundIn()
    private var calls: Calls?, watching: [NSObjectProtocol] = [], breaks = SoundBreak()
    private let gate = NSLock()                 // held for a moment only: the machine's thread takes `waiting` between two slices
    private var waiting: [(OpaquePointer) -> Void] = []
    private var stopping = false
    var device: Device?                                    // the main thread's
    private var current: (Program, Options)?, fastest = 60.0       // pictures a second
    var program: Program? { current?.0 }                 // the one that runs, or ran last
    var midi: MIDIDevices? { didSet { midi?.changed = { [weak self] in self?.route() } } }     // the main thread's
    /// To the device when it is chosen and here, to the synthesizer when not.
    private func route() { let out = midi?.playing != nil; gate.withLock { if playing { waiting.append { machine_midi_to($0, !out, out) } } } }
    private var playing = false                 // as `running`, for other threads
    private let sound = UnsafeMutablePointer<SoundCounts>.allocate(capacity: 1)
    private var report: Report?
    @Published private(set) var lastReport: URL?
    #if MIDIDOS_TESTING
    var attempt: Attempt?                       // a run by itself: the testing build's
    var attempted: (@MainActor (Bool) -> Void)?            // it is over; true: Stop was pressed
    @Published var judging: URL?                // the report of a run a person made, to say how it was
    private var seconds = 0.0, keys: [KeyScript.Press] = []
    #endif

    func start(_ p: Program) {
        guard !running else { return }
        #if MIDIDOS_TESTING
        let options = attempt?.options ?? Options.of(p); seconds = attempt?.seconds ?? 0; keys = attempt?.keys ?? []; Notes.shared.begin()
        #else
        let options = Options.of(p)
        #endif
        let program = p.name, data = Library.d
        do { try FileManager.default.createDirectory(at: data, withIntermediateDirectories: true) } catch { problem = error.localizedDescription; return }
        let level = self.device?.level ?? .full; fastest = level == .light ? 30 : 60; current = (p, options)
        let device = UIDevice.current.userInterfaceIdiom == .pad ? "ipad" : "iphone"
        let env = ["PATH=C:\\", "COMSPEC=C:\\COMMAND.COM", "BLASTER=A220 I7 D1 H5 T6", "ULTRASND=240,3,3,5,5", "ANSIHOST=1", "AH_HOST=mididos", "AH_DEVICE=\(device)",
                   "AH_MEMORY=32", "AH_SOUND=gus,sb16,opl,speaker,midi", "AH_MIDIIN=1", "AH_INPUT=touch,mouse,keyboard", "AH_LFN=1", "AH_SOUNDIN=\(SoundIn.allowed ? 1 : 0)"] + (level == .light ? ["AH_MIXER=0"] : [])
        machine = make(c: p.drive, d: data.path, env: env, mips: options.speed.mips, noVesa: options.noVesa, voices: level == .light ? 32 : 0)
        guard let machine, machine_start(machine, p.path, options.arguments) else {
            machine_free(self.machine); self.machine = nil; problem = "\(program) cannot be started."; return
        }
        sound.initialize(to: SoundCounts())
        do { try startSound(machine) } catch { machine_free(machine); self.machine = nil; problem = "There is no sound: \(error.localizedDescription)"; return }
        running = true; gate.withLock { stopping = false; waiting = []; playing = true }; route()
        midi?.wire.onInput { [weak self] bytes in
            guard let self else { return }
            gate.withLock { if self.playing { self.waiting.append { m in bytes.withUnsafeBufferPointer { machine_midi_in(m, $0.baseAddress, Int32($0.count)) } } } }
        }
        size = nil; display.clear(); lastReport = nil
        #if MIDIDOS_TESTING
        let trying = "folder=\(p.path.split(separator: "\\").dropFirst().dropLast().first.map(String.init) ?? "-")\n\(attempt?.label ?? "by=person")\narguments=\(options.arguments)\n"
        #else
        let trying = ""
        #endif
        report = Report(program: program, options: options, midi: midi?.playing == nil ? "synth" : "device", keyboards: midi?.keyboards ?? 0, measured: self.device?.measured, level: level, trying: trying)
        UIApplication.shared.isIdleTimerDisabled = true
        let thread = Thread { [self] in work(machine) }
        thread.qualityOfService = .userInteractive; thread.name = "mididos machine"; thread.start()
    }
    func stop() { gate.withLock { stopping = true } }

    private func make(c: String, d: String, env: [String], mips: Double, noVesa: Bool, voices: Int32) -> OpaquePointer? {
        let strings = env.map { strdup($0) }, cc = strdup(c), dd = strdup(d)                    // kept while the app runs: a few hundred bytes a start
        let list = UnsafeMutablePointer<UnsafePointer<CChar>?>.allocate(capacity: strings.count + 1)
        for (i, s) in strings.enumerated() { list[i] = UnsafePointer(s) }
        list[strings.count] = nil
        var setup = MachineSetup()
        setup.drive_c = UnsafePointer(cc); setup.drive_d = UnsafePointer(dd); setup.env = UnsafePointer(list)
        #if MIDIDOS_TESTING
        setup.text = { _, line in if let line { Notes.shared.add(String(cString: line)) } }
        #endif
        setup.synth = true; setup.mips = mips; setup.no_vesa = noVesa; setup.voices = voices
        let bank = Bundle.main.path(forResource: "FluidR3_GM", ofType: "sf2").flatMap { strdup($0) }; defer { free(bank) }      // the machine keeps its own copy
        setup.bank = UnsafePointer(bank)
        let calls = Calls(midi?.wire, self); self.calls = calls          // kept until the next machine is made
        setup.user = Unmanaged.passUnretained(calls).toOpaque()
        if calls.wire != nil {
            setup.midi_out = { user, bytes, count in
                guard let user, let bytes else { return }
                Unmanaged<Calls>.fromOpaque(user).takeUnretainedValue().wire?.send(bytes, Int(count))
            }
            setup.midi_out_off = true
        }
        setup.sound_in = { user, on in
            guard let user else { return }
            let calls = Unmanaged<Calls>.fromOpaque(user).takeUnretainedValue()
            DispatchQueue.main.async { calls.session?.soundIn(on) }
        }
        return machine_new(&setup)
    }
    private func work(_ m: OpaquePointer) {
        #if MIDIDOS_TESTING
        var pressed = 0, timed = false
        #endif
        let began = CACurrentMediaTime(), pause = 1 / fastest; var shown = began, told = began, more = true, pictures = 0, stopped = false, drawn = CGSize.zero
        while more {
            gate.lock(); let todo = waiting; waiting.removeAll(); let end = stopping; gate.unlock()
            todo.forEach { $0(m) }
            #if MIDIDOS_TESTING
            let before = CACurrentMediaTime()
            while pressed < keys.count, before - began >= keys[pressed].time { machine_key(m, keys[pressed].code, keys[pressed].down); pressed += 1 }
            #endif
            more = machine_run(m) && !end; stopped = end
            let now = CACurrentMediaTime()
            #if MIDIDOS_TESTING
            report?.profile.slice(now - before)
            if more, seconds > 0, now - began >= seconds { more = false; stopped = true; timed = true }
            #endif
            if now - shown >= pause, machine_picture_changed(m) { shown = now; pictures += 1; if let new = display.take(m), new != drawn { drawn = new; DispatchQueue.main.async { self.size = new } }
                #if MIDIDOS_TESTING
                report?.profile.picture(CACurrentMediaTime() - now)
                #endif
            }
            if now - told >= 1 {
                told = now
                let percent = report?.second(cpu: cpu(), counts: machine_counts(m), pictures: pictures, sound: sound) ?? 0
                DispatchQueue.main.async { self.load = "\(percent)%" }
            }
        }
        let code = machine_exit_code(m), crashed = machine_crashed(m), divided = machine_divided(m)
        #if MIDIDOS_TESTING
        if let f = report?.file { Profile.save(m, beside: f) }
        let ending = "crashed=\(crashed ? 1 : 0) divided=\(divided ? 1 : 0) timed=\(timed ? 1 : 0)\n", byPerson = stopped && !timed
        #endif
        DispatchQueue.main.async { [self] in
            ear.stop(); watchNoMore()
            engine?.stop(); engine = nil; midi?.wire.onInput(nil); gate.withLock { playing = false }; machine_free(m); machine = nil; running = false
            UIApplication.shared.isIdleTimerDisabled = false
            #if MIDIDOS_TESTING
            let r = report?.end(code: code, stopped: stopped, sound: sound.pointee, ending: ending); lastRun = r?.line ?? "No report could be written."
            lastReport = report?.file; report = nil
            count(r, crashed, alone: attempt != nil)
            if attempt != nil { attempted?(byPerson); return }               // nobody is there to be told
            if let (p, _) = current, p.path != "C:\\COMMAND.COM" { judging = lastReport }
            #else
            let r = report?.end(code: code, stopped: stopped, sound: sound.pointee); lastRun = r?.line ?? "No report could be written."
            lastReport = report?.file; report = nil
            count(r, crashed, alone: false)
            #endif
            if let r, let (p, o) = current { device?.learn(from: r, program: p, options: o) }
            if divided, let (p, o) = current { device?.divided(p, options: o) }
            if crashed { problem = "\(current?.0.name ?? "The program") did something the computer in MIDIDOS cannot go on from, and was ended. What it had saved is there." }
        }
    }
    /// The program's statistics.
    private func count(_ r: Report.Result?, _ crashed: Bool, alone: Bool) {
        guard let r, let (p, o) = current else { return }
        var run = r.run; run.crashed = crashed; run.speed = o.speed.rawValue; Statistics.add(run, to: p.key, alone: alone)
    }
    private func cpu() -> Double { var t = timespec(); clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return Double(t.tv_sec) + Double(t.tv_nsec) / 1e9 }
    private func startSound(_ m: OpaquePointer) throws {
        let s = AVAudioSession.sharedInstance()
        try s.setCategory(.playback); try s.setPreferredSampleRate(Double(MACHINE_RATE)); try s.setPreferredIOBufferDuration(0.01); try s.setActive(true)
        let engine = AVAudioEngine(), format = AVAudioFormat(standardFormatWithSampleRate: Double(MACHINE_RATE), channels: 2)!
        let block = UnsafeMutablePointer<Int16>.allocate(capacity: 1024)
        #if MIDIDOS_TESTING
        let detail = Profile.detail, times = Profile.took          // made here: the sound thread must not be the first to ask
        #endif
        let node = AVAudioSourceNode(format: format) { [sound] _, time, count, list in
            #if MIDIDOS_TESTING
            var peak: Int32 = 0
            #endif
            let out = UnsafeMutableAudioBufferListPointer(list), began = CACurrentMediaTime()
            var at = 0
            while at < Int(count) {                                  // 512 frames a call at most
                let n = min(512, Int(count) - at)
                machine_audio(m, block, Int32(n))
                for (c, b) in out.enumerated() { let f = b.mData!.assumingMemoryBound(to: Float.self); for i in 0..<n { f[at + i] = Float(block[i * 2 + min(c, 1)]) / 32768 } }
                #if MIDIDOS_TESTING
                for i in 0..<n * 2 { peak = max(peak, abs(Int32(block[i]))) }
                #endif
                at += n
            }
            let took = CACurrentMediaTime() - began, start = time.pointee.mSampleTime
            #if MIDIDOS_TESTING
            Profile.block(detail, times, peak: peak, share: took * format.sampleRate / Double(count))
            #endif
            sound.pointee.blocks += 1; sound.pointee.busy += took; sound.pointee.longest = max(sound.pointee.longest, took)
            if took > Double(count) / format.sampleRate { sound.pointee.late += 1 }
            if sound.pointee.next >= 0, start > sound.pointee.next + 1 { sound.pointee.gaps += 1 }
            sound.pointee.next = start + Double(count)
            return noErr
        }
        engine.attach(node); engine.connect(node, to: engine.mainMixerNode, format: format)
        try engine.start(); self.engine = engine
        breaks = SoundBreak()
        func watch(_ name: Notification.Name, _ object: Any?, _ job: @escaping (Session, Notification) -> Void) {
            watching.append(NotificationCenter.default.addObserver(forName: name, object: object, queue: .main) { [weak self] n in if let self { job(self, n) } })
        }
        // the system stops it when the way out changes: headphones, or the first recording
        watch(.AVAudioEngineConfigurationChange, engine) { s, _ in if !s.breaks.held { s.again() } }
        // and for a call, an alarm, Siri or another app. The program runs on without sound meanwhile, unless the system holds the whole app
        watch(AVAudioSession.interruptionNotification, s) { s, n in s.interrupted(n) }
        // the end of a break is not always told: coming to the front is as good
        watch(UIApplication.didBecomeActiveNotification, nil) { s, _ in s.again() }
        watch(AVAudioSession.mediaServicesWereResetNotification, s) { s, _ in s.afresh() }
    }
    private func watchNoMore() { watching.forEach(NotificationCenter.default.removeObserver); watching = [] }
    private func interrupted(_ n: Notification) {
        guard let kind = (n.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt).flatMap(AVAudioSession.InterruptionType.init) else { return }
        // told late, when the app wakes: it was held with its sound on. No end follows
        let slept = (n.userInfo?[AVAudioSessionInterruptionReasonKey] as? UInt) == AVAudioSession.InterruptionReason.appWasSuspended.rawValue
        if kind == .began && !slept { breaks.began() } else { breaks.ended(); again() }
    }
    /// Starts the sound where it stands still, the microphone's too when a program records.
    private func again() {
        guard running, let machine, let engine else { return }
        do {
            if !engine.isRunning {
                try AVAudioSession.sharedInstance().setActive(true)
                sound.pointee.next = -1                          // the break itself is not a gap; the sound thread stands still here
                try engine.start()
            }
            breaks.ended(); try ear.again(machine)
        } catch {
            switch breaks.failed(front: UIApplication.shared.applicationState == .active) {
            case .wait: break
            case .again: DispatchQueue.main.asyncAfter(deadline: .now() + SoundBreak.pause) { [weak self, weak engine] in if let self, let engine, self.engine === engine { self.again() } }
            case .tell: problem = "The sound stopped: \(error.localizedDescription)"
            }
        }
    }
    /// The system's sound service began anew: what was made with the old one is of no use.
    private func afresh() {
        guard running, let machine else { return }
        watchNoMore(); engine?.stop(); engine = nil; ear.lost(); sound.pointee.next = -1
        do { try startSound(machine); if ear.records { engine?.pause(); try recording(); again() } } catch { problem = "The sound stopped: \(error.localizedDescription)" }
    }
    private func recording() throws {
        let s = AVAudioSession.sharedInstance()
        try s.setCategory(.playAndRecord, options: [.defaultToSpeaker, .allowBluetoothA2DP]); try s.setPreferredIOBufferDuration(0.01); try s.setActive(true)
    }
    /// A program begins to record, or has left off. The session goes on being one that records, so that the sound does not break off a second time.
    private func soundIn(_ on: Bool) {
        guard on, running, let machine else { if !on { ear.stop() }; return }
        ear.start(machine, prepare: { [weak self] in
            if AVAudioSession.sharedInstance().category != .playAndRecord { self?.engine?.pause(); try self?.recording() }
            self?.again()
        }, problem: { [weak self] in self?.again(); self?.problem = $0 })
    }

    // ---- what the person does
    func tap(_ code: Int32) { key(code, true); DispatchQueue.main.asyncAfter(deadline: .now() + 0.05) { self.key(code, false) } }
    /// Notes of our own piano, as if a connected keyboard had played them.
    func midiIn(_ bytes: [UInt8]) { gate.withLock { if playing { waiting.append { m in bytes.withUnsafeBufferPointer { machine_midi_in(m, $0.baseAddress, Int32($0.count)) } } } } }
    func key(_ code: Int32, _ down: Bool) { gate.withLock { if playing { waiting.append { machine_key($0, code, down) } } } }
    /// The mouse, in shares of the picture: 0 to 1 across and down.
    private var pointer = CGPoint(x: 0.5, y: 0.5), pressed: Int32 = 0
    func mouse(at p: CGPoint? = nil, by d: CGPoint = .zero, buttons: Int32? = nil) {
        let from = p ?? CGPoint(x: pointer.x + d.x, y: pointer.y + d.y)
        pointer = CGPoint(x: min(max(from.x, 0), 1), y: min(max(from.y, 0), 1)); pressed = buttons ?? pressed
        let x = Int32(min(65535, pointer.x * 65536)), y = Int32(min(65535, pointer.y * 65536)), b = pressed
        gate.withLock { if playing { waiting.append { machine_mouse($0, x, y, b) } } }
    }
    func click(_ button: Int32) {
        mouse(buttons: button)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.06) { if self.pressed == button { self.mouse(buttons: 0) } }
    }
    private static let plain = Array("\u{0}\u{1B}1234567890-=\u{8}\tqwertyuiop[]\r\u{0}asdfghjkl;'`\u{0}\\zxcvbnm,./\u{0}*\u{0} "), shifted = Array("\u{0}\u{1B}!@#$%^&*()_+\u{8}\tQWERTYUIOP{}\r\u{0}ASDFGHJKL:\"~\u{0}|ZXCVBNM<>?\u{0}*\u{0} ")
    func type(_ c: Character) {
        if let i = Self.plain.firstIndex(of: c), i > 0 { tap(Int32(i)) }
        else if let i = Self.shifted.firstIndex(of: c), i > 0 { key(0x2A, true); tap(Int32(i)); DispatchQueue.main.asyncAfter(deadline: .now() + 0.06) { self.key(0x2A, false) } }
    }
}
