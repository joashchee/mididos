// SPDX-License-Identifier: GPL-2.0-or-later
// One DOS program running: the emulator on its own thread, its sound to the speaker, its picture to the screen.
import AVFoundation
import CoreGraphics
import Foundation
#if os(iOS)
import UIKit
#endif

@MainActor
final class Session: ObservableObject {
    @Published private(set) var running = false
    @Published private(set) var started = false          // the first picture has arrived
    @Published var problem: String?

    /// The screen takes each new picture from here, without going through SwiftUI.
    var show: ((CGImage) -> Void)?

    private var engine: AVAudioEngine?
    private var pixels = [UInt8](repeating: 0, count: Int(MM_PICTURE_MAX))
    private var timer: Timer?
    private var latest: CGImage?

    func start(conf: URL, scratch: URL) {
        guard !running else { return }
        guard let core = Machine.corePath else {
            problem = "The emulator is missing from the app."
            return
        }
        running = true
        started = false
        latest = nil
        #if os(macOS)
        mm_set_direct_mouse(true)          // the DOS pointer follows the Mac's (ScreenView)
        #endif
        let thread = Thread { [self] in
            var why = [CChar](repeating: 0, count: 300)
            guard mm_start(core, conf.path, scratch.path, &why, why.count) else {
                let reason = String(cString: why)
                DispatchQueue.main.async { self.finish(reason) }
                return
            }
            let rate = mm_sample_rate()
            DispatchQueue.main.async { self.startSound(rate) }
            mm_run()
            DispatchQueue.main.async { self.finish(nil) }
        }
        thread.qualityOfService = .userInteractive
        thread.name = "mididos emulator"
        thread.start()
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 70, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated { self?.takePicture() }
        }
        #if os(iOS)
        UIApplication.shared.isIdleTimerDisabled = true
        #endif
    }

    func stop() { mm_stop() }

    private func finish(_ failure: String?) {
        timer?.invalidate()
        timer = nil
        engine?.stop()
        engine = nil
        running = false
        #if os(iOS)
        UIApplication.shared.isIdleTimerDisabled = false
        #endif
        if let failure { problem = failure }
    }

    private func startSound(_ rate: UInt32) {
        guard running else { return }
        do {
            #if os(iOS)
            try AVAudioSession.sharedInstance().setCategory(.playback)
            try AVAudioSession.sharedInstance().setPreferredIOBufferDuration(0.01)
            try AVAudioSession.sharedInstance().setActive(true)
            #endif
            let engine = AVAudioEngine()
            guard let format = AVAudioFormat(standardFormatWithSampleRate: Double(rate), channels: 2) else {
                throw Machine.Failure(errorDescription: "The sound format is not supported.")
            }
            let most = 8192
            let block = UnsafeMutablePointer<Int16>.allocate(capacity: most * 2)
            let source = AVAudioSourceNode(format: format) { _, _, count, list in
                let frames = min(Int(count), most)
                mm_read_audio(block, UInt32(frames))
                for (channel, output) in UnsafeMutableAudioBufferListPointer(list).enumerated() {
                    guard let samples = output.mData?.assumingMemoryBound(to: Float.self) else { continue }
                    for i in 0..<frames { samples[i] = Float(block[i * 2 + channel]) / 32768 }
                }
                return noErr
            }
            engine.attach(source)
            engine.connect(source, to: engine.mainMixerNode, format: format)
            try engine.start()
            self.engine = engine
        } catch {
            problem = "There is no sound: \(error.localizedDescription)"
        }
    }

    private func takePicture() {
        var width: UInt32 = 0, height: UInt32 = 0
        guard pixels.withUnsafeMutableBytes({ mm_read_picture($0.baseAddress, &width, &height) }) else {
            if let latest { show?(latest) }          // a screen made after the picture stopped changing still gets it
            return
        }
        let data = Data(pixels[0..<Int(width * height * 4)])
        let info = CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        guard let provider = CGDataProvider(data: data as CFData),
              let image = CGImage(width: Int(width), height: Int(height), bitsPerComponent: 8, bitsPerPixel: 32,
                                  bytesPerRow: Int(width) * 4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: info,
                                  provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
        else { return }
        latest = image
        if !started { started = true }
        show?(image)
    }
}
