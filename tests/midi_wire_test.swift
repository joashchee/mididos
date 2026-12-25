// MIDIWire against a virtual device and a virtual keyboard on this computer. Needs CoreMIDI's server; says so and passes when it is not there.
import CoreMIDI
import Foundation
@main struct Tests {
    static func main() {
        var client = MIDIClientRef(), device = MIDIEndpointRef(), keyboard = MIDIEndpointRef(), id: Int32 = 0
        let lock = NSLock(); var got: [UInt8] = [], played: [UInt8] = []
        guard MIDIClientCreateWithBlock("test" as CFString, &client, nil) == noErr,
              MIDIDestinationCreateWithBlock(client, "Test device" as CFString, &device, { l, _ in lock.lock(); for p in l.unsafeSequence() { got += p.bytes() }; lock.unlock() }) == noErr,
              MIDISourceCreate(client, "Test keyboard" as CFString, &keyboard) == noErr else { print("SKIP no CoreMIDI server here"); return }
        MIDIObjectGetIntegerProperty(device, kMIDIPropertyUniqueID, &id)
        let w = MIDIWire(); w.setup {}; w.onInput { b in lock.lock(); played += b; lock.unlock() }; _ = w.listen()
        func wait(_ ok: () -> Bool) -> Bool { for _ in 0..<100 { lock.lock(); let k = ok(); lock.unlock(); if k { return true }; RunLoop.current.run(until: Date().addingTimeInterval(0.02)) }; return false }
        var failed = false
        func check(_ what: String, _ ok: Bool) { print((ok ? "PASS " : "FAIL ") + what); if !ok { failed = true } }
        check("the device is listed", w.destinations().contains { $0.0.id == id && $0.0.name.contains("Test device") })
        w.send([0x90, 60, 100], 3); check("nothing goes out before one is chosen", !wait { !got.isEmpty })
        w.aim(id)
        let long: [UInt8] = [0xF0] + (0..<40000).map { UInt8($0 % 128) } + [0xF7]
        w.send([0x90, 60, 100], 3); w.send(long, long.count); w.send([0x80, 60, 0], 3)
        check("notes and a long SysEx arrive whole and in order", wait { got == [0x90, 60, 100] + long + [0x80, 60, 0] })
        var list = MIDIPacketList(); let p = MIDIPacketListInit(&list); _ = MIDIPacketListAdd(&list, 256, p, 0, 3, [0x91, 64, 90]); MIDIReceived(keyboard, &list)
        check("a keyboard is heard", wait { played == [0x91, 64, 90] })
        MIDIEndpointDispose(device); w.aim(id); lock.lock(); got = []; lock.unlock(); w.send([0x90, 1, 1], 3)
        check("an unplugged device is let go", !w.destinations().contains { $0.0.id == id } && !wait { !got.isEmpty })
        exit(failed ? 1 : 0)
    }
}
