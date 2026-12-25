import CoreMIDI
import Foundation

struct MIDIPlace: Hashable, Identifiable { let id: Int32, name: String }          // id: CoreMIDI's own, the same when it is plugged in again

/// CoreMIDI itself; its calls are made from any thread.
final class MIDIWire: @unchecked Sendable {
    private var client = MIDIClientRef(), input = MIDIPortRef(), output = MIDIPortRef()
    private let lock = NSLock(); private var target: MIDIEndpointRef = 0, take: (([UInt8]) -> Void)?
    private let list = UnsafeMutableRawPointer.allocate(byteCount: 65536 + 1024, alignment: 8)

    func setup(_ news: @escaping () -> Void) {
        MIDIClientCreateWithBlock("MIDIDOS" as CFString, &client) { note in if note.pointee.messageID == .msgSetupChanged { news() } }
        MIDIInputPortCreateWithBlock(client, "in" as CFString, &input) { [weak self] list, _ in
            guard let self else { return }
            lock.lock(); let take = take; lock.unlock()
            if let take { for packet in list.unsafeSequence() { take(Array(packet.bytes())) } }
        }
        MIDIOutputPortCreate(client, "out" as CFString, &output)
    }
    func onInput(_ f: (([UInt8]) -> Void)?) { lock.lock(); take = f; lock.unlock() }
    func listen() -> Int { let n = MIDIGetNumberOfSources(); for i in 0..<n { MIDIPortConnectSource(input, MIDIGetSource(i), nil) }; return n }
    func destinations() -> [(MIDIPlace, MIDIEndpointRef)] {
        (0..<MIDIGetNumberOfDestinations()).compactMap { i in
            let e = MIDIGetDestination(i); var id: Int32 = 0, offline: Int32 = 0, name: Unmanaged<CFString>?
            MIDIObjectGetIntegerProperty(e, kMIDIPropertyOffline, &offline)
            guard e != 0, offline == 0, MIDIObjectGetIntegerProperty(e, kMIDIPropertyUniqueID, &id) == noErr else { return nil }
            MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &name)
            return (MIDIPlace(id: id, name: name?.takeRetainedValue() as String? ?? "MIDI device"), e)
        }
    }
    func aim(_ id: Int32?) { let e = destinations().first { $0.0.id == id }?.1 ?? 0; lock.lock(); target = e; lock.unlock() }
    /// One whole message; the machine's thread alone.
    func send(_ bytes: UnsafePointer<UInt8>, _ count: Int) {
        lock.lock(); let to = target; lock.unlock()
        guard to != 0, count > 0, count <= 65535 else { return }
        let l = list.assumingMemoryBound(to: MIDIPacketList.self); var p = MIDIPacketListInit(l), at = 0
        while at < count {                              // a packet's own limit is far above a message's, but for a long SysEx
            let n = min(count - at, 16384)
            let next: UnsafeMutablePointer<MIDIPacket>? = MIDIPacketListAdd(l, 65536 + 1024, p, 0, n, bytes + at)
            guard let next else { return }
            p = next; at += n
        }
        MIDISend(output, to, l)
    }
}
