// Every MIDI keyboard that is connected plays into the DOS program (the MPU-401).
import CoreMIDI

final class MIDIInput {
    private var client = MIDIClientRef(), port = MIDIPortRef()
    var count: Int { MIDIGetNumberOfSources() }
    /// `take` is called on CoreMIDI's own thread.
    init(_ take: @escaping ([UInt8]) -> Void) {
        MIDIClientCreateWithBlock("MIDIDOS" as CFString, &client) { [weak self] note in
            if note.pointee.messageID == .msgSetupChanged { self?.connect() }
        }
        MIDIInputPortCreateWithBlock(client, "in" as CFString, &port) { list, _ in
            for packet in list.unsafeSequence() { take(Array(packet.bytes())) }
        }
        connect()
    }
    private func connect() { for i in 0..<MIDIGetNumberOfSources() { MIDIPortConnectSource(port, MIDIGetSource(i), nil) } }
    deinit { MIDIClientDispose(client) }
}
