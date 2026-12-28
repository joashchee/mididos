// SPDX-License-Identifier: GPL-2.0-or-later
// `mididos.app/Contents/MacOS/mididos --selftest FOLDER PROGRAM [SECONDS [DATA_FOLDER]]`: runs a program with no window, as the app would,
// and ends with 0 when it finished by itself, 124 when the time ran out.
#if os(macOS)
import Foundation

enum SelfTest {
    static func run(_ arguments: [String]) -> Int32 {
        guard arguments.count >= 2 else {
            FileHandle.standardError.write(Data("usage: mididos --selftest FOLDER PROGRAM [SECONDS [DATA_FOLDER]]\n".utf8))
            return 2
        }
        let limit = arguments.count > 2 ? Double(arguments[2]) ?? 60 : 60
        let folder = URL(fileURLWithPath: arguments[0], isDirectory: true)
        // DOS would only say "Illegal command" and end, which looks like a program that ended at once
        guard FileManager.default.fileExists(atPath: folder.appendingPathComponent(arguments[1].replacingOccurrences(of: "\\", with: "/")).path) else {
            FileHandle.standardError.write(Data("There is no \(arguments[1]) in \(arguments[0]).\n".utf8))
            return 1
        }
        let scratch = ProcessInfo.processInfo.environment["TMPDIR"].map { URL(fileURLWithPath: $0, isDirectory: true) }
            ?? FileManager.default.temporaryDirectory
        do {
            let conf = try Machine.prepare(folder: folder, data: arguments.count > 3 ? URL(fileURLWithPath: arguments[3], isDirectory: true) : nil, program: Program(path: arguments[1].uppercased()), cycles: 8000,
                                           midi: false, version: Machine.version, scratch: scratch)
            guard let core = Machine.corePath else { return 2 }
            var why = [CChar](repeating: 0, count: 300)
            guard mm_start(core, conf.path, scratch.path, &why, why.count) else {
                FileHandle.standardError.write(Data((String(cString: why) + "\n").utf8))
                return mm_ended() ? 0 : 1          // ended before its first picture: it ran
            }
        } catch {
            FileHandle.standardError.write(Data((error.localizedDescription + "\n").utf8))
            return 1
        }
        // something has to take the sound at its real rate, or the emulator runs ahead
        var timedOut = false
        let listener = Thread {
            var block = [Int16](repeating: 0, count: 960)
            let began = Date()
            while !mm_ended() {
                mm_read_audio(&block, 480)
                if Date().timeIntervalSince(began) > limit { timedOut = true; mm_stop() }
                Thread.sleep(forTimeInterval: 0.01)
            }
        }
        listener.start()
        mm_run()
        let figures = mm_figures_now()
        print("ran \(Int(figures.seconds)) s, \(figures.frames) frames")
        return timedOut ? 124 : 0
    }
}
#endif
