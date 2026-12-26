// SPDX-License-Identifier: GPL-2.0-or-later
// The DOSBox configuration the core is given on Apple platforms: the machine of config/r36s.conf, with the CPU core and
// cycles each platform allows. The App Store lets the Mac generate code (the recompiler) but not iOS or iPadOS.
import Foundation

public struct MachineConfig {
    public var cycles: Int
    public var midiToHost: Bool
    /// A plain VGA, for a program that goes wrong with an SVGA card.
    public var noVesa: Bool

    public init(cycles: Int = 8000, midiToHost: Bool = true, noVesa: Bool = false) {
        self.cycles = cycles
        self.midiToHost = midiToHost
        self.noVesa = noVesa
    }

    public static var cpuCore: String {
        #if os(macOS)
        return "dynamic"
        #else
        return "normal"
        #endif
    }

    /// `folder` is mounted as C:, `data` as D:, and `program` run; the emulator ends when it does.
    public func text(folder: String, data: String? = nil, program: String) -> String {
        let d = data.map { "\nmount d \"\($0)\"" } ?? ""
        let midi = midiToHost ? "mididevice = default\nmidiconfig = frontend" : "mididevice = none"
        return """
        [dosbox]
        machine = \(noVesa ? "vgaonly" : "svga_s3")
        memsize = 16
        [cpu]
        core = \(Self.cpuCore)
        cycles = fixed \(cycles)
        [mixer]
        rate = 48000
        [midi]
        \(midi)
        [sblaster]
        sbtype = sb16
        sbbase = 220
        irq = 7
        dma = 1
        hdma = 5
        oplmode = auto
        oplemu = default
        [gus]
        gus = true
        gusbase = 240
        gusirq = 5
        gusdma = 3
        ultradir = C:\\ULTRASND
        [speaker]
        pcspeaker = true
        disney = true
        [joystick]
        joysticktype = none
        [autoexec]
        @echo off
        mount c "\(folder)"\(d)
        c:
        \(program)
        exit

        """
    }
}
