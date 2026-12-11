// SPDX-License-Identifier: GPL-2.0-or-later
// CoreMIDI both ways: what the DOS program sends goes to the chosen destination, and every source is listened to.
import CoreMIDI
import Foundation

final class MIDILink {
    private let output: MIDIOutput
    private var client = MIDIClientRef()
    private var port = MIDIPortRef()

    init() throws {
        output = try MIDIOutput()
        var status = MIDIClientCreateWithBlock("mididos input" as CFString, &client) { [weak self] _ in
            // a device came or went: listen to what is there now
            self?.listen()
        }
        guard status == noErr else { throw MIDIOutput.Failure.client(status) }
        status = MIDIInputPortCreateWithBlock(client, "mididos in" as CFString, &port) { list, _ in
            for packet in list.unsafeSequence() {
                let length = Int(packet.pointee.length)
                withUnsafeBytes(of: packet.pointee.data) { bytes in
                    // a packet may be longer than the 256 bytes the structure declares
                    let start = bytes.baseAddress!.assumingMemoryBound(to: UInt8.self)
                    mm_midi_received(start, min(length, bytes.count))
                }
            }
        }
        guard status == noErr else { throw MIDIOutput.Failure.port(status) }
        listen()
    }

    deinit { MIDIClientDispose(client) }

    /// Connecting a source that is already connected does nothing.
    private func listen() {
        for index in 0..<MIDIGetNumberOfSources() { MIDIPortConnectSource(port, MIDIGetSource(index), nil) }
    }

    /// Where the next run's MIDI goes; 0 is nowhere.
    func send(to destination: MIDIEndpointRef) {
        output.destination = destination
        mm_set_midi({ context, data, length in
            guard let context, let data else { return }
            let output = Unmanaged<MIDIOutput>.fromOpaque(context).takeUnretainedValue()
            for i in 0..<length { output.write(data[i]) }
            output.flush()
        }, Unmanaged.passUnretained(output).toOpaque())
    }
}
