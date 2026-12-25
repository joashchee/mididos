// The microphone, or whatever sound input is connected: it runs only while a program records (the machine says when), and asks for permission then.
import AVFoundation

final class SoundIn {
    static var allowed: Bool { AVAudioSession.sharedInstance().recordPermission != .denied }
    private var engine: AVAudioEngine?, wanted = false
    private(set) var records = false                    // it has begun; a break in the sound does not end it
    private let block = UnsafeMutablePointer<Int16>.allocate(capacity: 4096)
    deinit { block.deallocate() }

    /// All of it on the main thread. `prepare` lets the sound session play and record.
    func start(_ machine: OpaquePointer, prepare: @escaping () throws -> Void, problem: @escaping (String) -> Void) {
        wanted = true
        AVAudioSession.sharedInstance().requestRecordPermission { [weak self] yes in
            DispatchQueue.main.async {
                guard let self, self.wanted, self.engine == nil else { return }      // the program may have ended meanwhile
                guard yes else { problem("This program records sound, and MIDIDOS may not use the microphone. Allow it in Settings, Privacy & Security, Microphone; until then it records silence."); return }
                do { try prepare(); try self.listen(machine) } catch { self.engine = nil; problem("Nothing can be recorded: \(error.localizedDescription)") }
            }
        }
    }
    /// When it returns the machine is no longer touched.
    func stop() { wanted = false; records = false; engine?.stop(); engine = nil }
    /// After a break in the sound: a new engine, as the way in may be another.
    func again(_ machine: OpaquePointer) throws {
        guard records, engine?.isRunning != true else { return }
        engine?.stop(); engine = nil; try listen(machine)
    }
    func lost() { engine?.stop(); engine = nil }

    private func listen(_ machine: OpaquePointer) throws {
        let engine = AVAudioEngine(), format = engine.inputNode.outputFormat(forBus: 0), rate = Int32(format.sampleRate), block = block
        guard rate > 0, format.channelCount > 0 else { throw NSError(domain: "MIDIDOS", code: 1, userInfo: [NSLocalizedDescriptionKey: "there is no sound input."]) }
        let node = AVAudioSinkNode { _, count, list in           // the first channel, as it comes: the machine makes the program's rate of it
            guard let b = UnsafeMutableAudioBufferListPointer(UnsafeMutablePointer(mutating: list)).first, let from = b.mData?.assumingMemoryBound(to: Float.self) else { return noErr }
            let step = max(1, Int(b.mNumberChannels)), n = Int(count)      // 1 unless the channels lie side by side
            var at = 0
            while at < n {
                let k = min(4096, n - at)
                for i in 0..<k { block[i] = Int16(max(-32768, min(32767, (from[(at + i) * step] * 32768).rounded()))) }
                machine_sound_in(machine, block, Int32(k), rate); at += k
            }
            return noErr
        }
        engine.attach(node); engine.connect(engine.inputNode, to: node, format: format)
        try engine.start(); self.engine = engine; records = true
    }
}
