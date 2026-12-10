// SPDX-License-Identifier: GPL-2.0-or-later
// The DOS program's MIDI bytes (libretro's retro_midi_interface write and flush) to a CoreMIDI destination.
// Type-checked only: never run, and not yet connected to the core.
import CoreMIDI
import Foundation

public final class MIDIOutput {
    public struct Destination: Identifiable {
        public let id: MIDIEndpointRef
        public let name: String
    }

    public enum Failure: Error { case client(OSStatus), port(OSStatus) }

    private var client = MIDIClientRef()
    private var port = MIDIPortRef()
    private var pending: [UInt8] = []
    public var destination: MIDIEndpointRef = 0

    public init() throws {
        var status = MIDIClientCreateWithBlock("mididos" as CFString, &client, nil)
        guard status == noErr else { throw Failure.client(status) }
        status = MIDIOutputPortCreate(client, "mididos out" as CFString, &port)
        guard status == noErr else { throw Failure.port(status) }
    }

    deinit { MIDIClientDispose(client) }

    public static func destinations() -> [Destination] {
        (0..<MIDIGetNumberOfDestinations()).map { index in
            let endpoint = MIDIGetDestination(index)
            var name: Unmanaged<CFString>?
            MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &name)
            return Destination(id: endpoint, name: name?.takeRetainedValue() as String? ?? "MIDI destination")
        }
    }

    /// One byte from the emulated MPU-401. Sent on `flush`, which the core calls once a frame.
    public func write(_ byte: UInt8) { pending.append(byte) }

    /// Sends what has gathered. MIDI 1.0 byte stream; long system-exclusive data goes in pieces of 256 bytes.
    @discardableResult
    public func flush() -> Bool {
        guard destination != 0, !pending.isEmpty else { pending.removeAll(); return false }
        var ok = true
        var start = 0
        while start < pending.count {
            let chunk = Array(pending[start..<min(start + 256, pending.count)])
            var list = MIDIPacketList()
            let packet = MIDIPacketListInit(&list)
            _ = MIDIPacketListAdd(&list, MemoryLayout<MIDIPacketList>.size, packet, 0, chunk.count, chunk)
            ok = MIDISend(port, destination, &list) == noErr && ok
            start += chunk.count
        }
        pending.removeAll(keepingCapacity: true)
        return ok
    }
}
