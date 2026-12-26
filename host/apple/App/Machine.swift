// SPDX-License-Identifier: GPL-2.0-or-later
// Preparing a run: finding the programs in a folder, writing the machine's settings, and telling DOS what it runs on.
import CoreMIDI
import Foundation
#if os(iOS)
import UIKit
#endif

struct Program: Identifiable, Hashable {
    /// From the folder that is C:, with DOS's backslashes: `GAMES\PLAY.EXE`.
    let path: String
    var id: String { path }
}

enum Machine {
    /// Programs DOS can start, in the folder and the folders inside it, `depth` of them deep. Only names DOS can type (8.3).
    static func programs(in folder: URL, depth: Int = 1) throws -> [Program] {
        let files = FileManager.default
        func list(_ at: URL) throws -> [URL] {
            try files.contentsOfDirectory(at: at, includingPropertiesForKeys: [.isDirectoryKey], options: [.skipsHiddenFiles])
        }
        var found: [Program] = []
        func look(_ items: [URL], _ before: String, _ deeper: Int) {
            for item in items {
                let name = item.lastPathComponent
                if (try? item.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true {
                    if deeper > 0, isShortName(name) { look((try? list(item)) ?? [], before + name + "\\", deeper - 1) }
                } else if isProgram(name) {
                    found.append(Program(path: (before + name).uppercased()))
                }
            }
        }
        look(try list(folder), "", depth)
        return found.sorted { $0.path < $1.path }
    }

    static func isShortName(_ name: String) -> Bool {
        let parts = name.split(separator: ".", omittingEmptySubsequences: false)
        guard parts.count <= 2, let base = parts.first, (1...8).contains(base.count),
              parts.count == 1 || parts[1].count <= 3 else { return false }
        let allowed = Set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-!#$%&'()@^`{}~")
        return parts.joined().uppercased().allSatisfy { allowed.contains($0) }
    }

    static func isProgram(_ name: String) -> Bool {
        isShortName(name) && ["EXE", "COM", "BAT"].contains((name as NSString).pathExtension.uppercased())
    }

    /// The lines of [autoexec] that start the program from its own folder. A batch file is called, so that DOS comes back.
    static func command(for program: Program) -> String {
        var parts = program.path.split(separator: "\\").map(String.init)
        let name = parts.removeLast()
        let go = parts.map { "cd \($0)\n" }.joined()
        return go + (name.hasSuffix(".BAT") ? "call \(name)" : name)
    }

    static var device: String {
        #if os(macOS)
        return "mac"
        #else
        return UIDevice.current.userInterfaceIdiom == .pad ? "ipad" : "iphone"
        #endif
    }

    struct Failure: LocalizedError {
        let errorDescription: String?
    }

    /// Writes the settings file the emulator is given, into `scratch`, and returns it. `folder` is C:, `data` is D:. `midi`: a MIDI output is chosen.
    static func prepare(folder: URL, data: URL?, program: Program, cycles: Int, noVesa: Bool = false, midi: Bool, version: String, scratch: URL) throws -> URL {
        guard !folder.path.contains("\""), data?.path.contains("\"") != true else {
            throw Failure(errorDescription: "The folder's name has a quotation mark in it, which DOS cannot take. Rename the folder.")
        }
        let plain = scratch.appendingPathComponent("machine.conf")
        let told = scratch.appendingPathComponent("run.conf")
        try MachineConfig(cycles: cycles, midiToHost: false, noVesa: noVesa)
            .text(folder: folder.path, data: data?.path, program: command(for: program))
            .write(to: plain, atomically: false, encoding: .utf8)
        let written = version.withCString { versionText in
            device.withCString { deviceText in
                var machine = mm_machine()
                machine.version = versionText
                machine.device = deviceText
                #if os(iOS)
                machine.touch = 1
                #endif
                machine.midi = midi ? 1 : 0
                machine.midi_port = 1
                // every source is listened to (MIDILink), so a source there now plays into DOS
                machine.midi_in = MIDIGetNumberOfSources() > 0 ? 1 : 0
                machine.cores = Int32(ProcessInfo.processInfo.processorCount)
                return mm_report(&machine, plain.path, told.path, scratch.appendingPathComponent("ANSIHOST.TXT").path)
            }
        }
        guard written != 0 else { throw Failure(errorDescription: "The settings for DOS could not be written.") }
        return told
    }

    static var version: String { Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "dev" }

    /// The emulator inside the app.
    static var corePath: String? {
        guard let frameworks = Bundle.main.privateFrameworksPath else { return nil }
        #if os(macOS)
        return frameworks + "/dosbox_pure_libretro.dylib"
        #else
        return frameworks + "/dosbox_pure_libretro_ios.dylib"
        #endif
    }
}
