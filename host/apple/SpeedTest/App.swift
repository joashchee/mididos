// SPDX-License-Identifier: GPL-2.0-or-later
// A throwaway app that answers one question: how fast is the interpreter core on this iPhone or iPad? It runs IO Checker's
// self-run (nine sound loads) from the app's own folder in Files and shows its report. Not the mididos app, never released.
import AVFoundation
import SwiftUI
import UIKit

@main
struct SpeedTestApp: App {
    var body: some Scene { WindowGroup { ContentView(model: SpeedTest()) } }
}

@MainActor
final class SpeedTest: ObservableObject {
    enum State { case idle, running, done }

    @Published var state = State.idle
    @Published var cycles = 8000
    @Published var picture: CGImage?
    @Published var seconds = 0
    @Published var underruns = 0
    @Published var report = ""
    @Published var reportFile: URL?
    @Published var problem: String?

    private let documents = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    private let engine = AVAudioEngine()
    private var pixels = [UInt8](repeating: 0, count: Int(MM_PICTURE_MAX))
    private var timer: Timer?

    /// The folder holding IOCHECK.EXE: the app's folder, or one folder inside it.
    private func programFolder() -> URL? {
        let files = FileManager.default
        let inside = (try? files.contentsOfDirectory(at: documents, includingPropertiesForKeys: nil)) ?? []
        return ([documents] + inside).first { folder in
            let names = (try? files.contentsOfDirectory(atPath: folder.path)) ?? []
            return names.contains { $0.uppercased() == "IOCHECK.EXE" }
        }
    }

    func start() {
        guard let folder = programFolder() else {
            problem = "IOCHECK.EXE was not found. In the Files app, copy the IO Checker folder into On My "
                + "\(UIDevice.current.model) > mididos speed, then press Run again."
            return
        }
        let reportFromDOS = folder.appendingPathComponent("IOCHECK.TXT")
        try? FileManager.default.removeItem(at: reportFromDOS)
        let scratch = FileManager.default.temporaryDirectory
        let conf = scratch.appendingPathComponent("speed.conf")
        do {
            try MachineConfig(cycles: cycles, midiToHost: false)
                .text(folder: folder.path, program: "IOCHECK /A")
                .write(to: conf, atomically: true, encoding: .utf8)
            try AVAudioSession.sharedInstance().setCategory(.playback)
            try AVAudioSession.sharedInstance().setActive(true)
        } catch {
            problem = "The test could not be prepared: \(error.localizedDescription)"
            return
        }
        guard let core = Bundle.main.privateFrameworksPath.map({ $0 + "/dosbox_pure_libretro_ios.dylib" }) else {
            problem = "The emulator is missing from the app."
            return
        }
        var why = [CChar](repeating: 0, count: 300)
        guard mm_start(core, conf.path, scratch.path, &why, why.count) else {
            problem = String(cString: why) + " Close the app and open it again."
            return
        }
        do { try startSound() } catch {
            problem = "There is no sound, so the figures would mean nothing: \(error.localizedDescription) Close the app and open it again."
            return
        }
        state = .running
        UIApplication.shared.isIdleTimerDisabled = true
        let thread = Thread { mm_run() }
        thread.qualityOfService = .userInteractive
        thread.start()
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 30, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.tick(reportFromDOS) }
        }
    }

    private func startSound() throws {
        let format = AVAudioFormat(standardFormatWithSampleRate: Double(mm_sample_rate()), channels: 2)!
        let most = 8192
        let block = UnsafeMutablePointer<Int16>.allocate(capacity: most * 2)
        let source = AVAudioSourceNode(format: format) { _, _, count, list in
            let frames = min(Int(count), most)
            mm_read_audio(block, UInt32(frames))
            let outputs = UnsafeMutableAudioBufferListPointer(list)
            for (channel, output) in outputs.enumerated() {
                guard let samples = output.mData?.assumingMemoryBound(to: Float.self) else { continue }
                for i in 0..<frames { samples[i] = Float(block[i * 2 + channel]) / 32768 }
            }
            return noErr
        }
        engine.attach(source)
        engine.connect(source, to: engine.mainMixerNode, format: format)
        try engine.start()
    }

    private func tick(_ reportFromDOS: URL) {
        var width: UInt32 = 0, height: UInt32 = 0
        if pixels.withUnsafeMutableBytes({ mm_read_picture($0.baseAddress, &width, &height) }) {
            picture = image(Int(width), Int(height))
        }
        let figures = mm_figures_now()
        seconds = Int(figures.seconds)
        underruns = Int(figures.underruns)
        if mm_ended() { finish(figures, reportFromDOS) }
    }

    private func image(_ width: Int, _ height: Int) -> CGImage? {
        let data = Data(pixels[0..<(width * height * 4)])
        guard let provider = CGDataProvider(data: data as CFData) else { return nil }
        let info = CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        return CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4,
                       space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: info, provider: provider, decode: nil,
                       shouldInterpolate: false, intent: .defaultIntent)
    }

    private func finish(_ figures: mm_figures, _ reportFromDOS: URL) {
        timer?.invalidate()
        engine.stop()
        UIApplication.shared.isIdleTimerDisabled = false
        state = .done

        var system = utsname()
        uname(&system)
        let model = withUnsafeBytes(of: &system.machine) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
        let heat = ["nominal", "fair", "serious", "critical"][min(ProcessInfo.processInfo.thermalState.rawValue, 3)]
        let share = figures.seconds > 0 ? Int(100 * figures.cpu_seconds / figures.seconds) : 0
        let fromDOS = try? String(contentsOf: reportFromDOS, encoding: .isoLatin1)
        report = """
        mididos speed test, interpreter core, \(cycles) cycles
        \(model), \(UIDevice.current.systemName) \(UIDevice.current.systemVersion)
        ran \(Int(figures.seconds)) s, \(share) % of one core, \(figures.underruns) sound underruns, heat at the end: \(heat)

        \(fromDOS ?? "IO Checker wrote no report.")
        """
        let file = documents.appendingPathComponent("speed-\(cycles).txt")
        do {
            try report.write(to: file, atomically: true, encoding: .utf8)
            reportFile = file
        } catch {
            problem = "The report could not be saved: \(error.localizedDescription)"
        }
    }
}

struct ContentView: View {
    @StateObject var model: SpeedTest

    init(model: @autoclosure @escaping () -> SpeedTest) { _model = StateObject(wrappedValue: model()) }

    var body: some View {
        VStack(spacing: 12) {
            switch model.state {
            case .idle:
                Text("mididos speed test").font(.title2)
                Text("Runs IO Checker's nine sound loads. Takes about 3 minutes. Keep the app open and the sound on.")
                    .multilineTextAlignment(.center)
                Picker("Cycles", selection: $model.cycles) {
                    ForEach([8000, 20000, 80000], id: \.self) { Text("\($0) cycles").tag($0) }
                }
                .pickerStyle(.segmented)
                Button("Run") { model.start() }.buttonStyle(.borderedProminent)
            case .running:
                if let picture = model.picture {
                    Image(decorative: picture, scale: 1).resizable().interpolation(.none).aspectRatio(4 / 3, contentMode: .fit)
                } else {
                    ProgressView("Starting DOS")
                }
                ProgressView(value: min(Double(model.seconds), 150), total: 150)
                Text("\(model.seconds) s, \(model.underruns) sound underruns")
            case .done:
                ScrollView {
                    Text(model.report).font(.system(.footnote, design: .monospaced))
                        .frame(maxWidth: .infinity, alignment: .leading)
                }
                if let file = model.reportFile { ShareLink("Share the report", item: file) }
                Text("To run again, close the app and open it.").font(.footnote)
            }
        }
        .padding()
        .alert("Problem", isPresented: Binding(get: { model.problem != nil }, set: { if !$0 { model.problem = nil } })) {
            Button("OK") {}
        } message: {
            Text(model.problem ?? "")
        }
    }
}
