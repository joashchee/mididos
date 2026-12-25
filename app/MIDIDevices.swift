// MIDI devices: every keyboard that is connected plays into the DOS program, and what the program plays goes to the synthesizer or a device.
import CoreAudioKit
import SwiftUI

/// The main thread's, but for `wire`.
final class MIDIDevices: ObservableObject {
    @Published private(set) var places: [MIDIPlace] = []
    @Published private(set) var keyboards = 0
    /// The device the person chose, connected or not; nil: the synthesizer.
    @Published private(set) var chosen: MIDIPlace?
    var playing: MIDIPlace? { places.first { $0 == chosen } }           // chosen and here
    var changed: () -> Void = {}
    let wire = MIDIWire()

    init() {
        if let name = UserDefaults.standard.string(forKey: "midi.name") { chosen = MIDIPlace(id: Int32(truncatingIfNeeded: UserDefaults.standard.integer(forKey: "midi.id")), name: name) }
        wire.setup { [weak self] in DispatchQueue.main.async { self?.look() } }
        look()
    }
    func choose(_ p: MIDIPlace?) {
        chosen = p
        UserDefaults.standard.set(p?.name, forKey: "midi.name"); UserDefaults.standard.set(p.map { Int($0.id) }, forKey: "midi.id")
        aim()
    }
    private func look() { places = wire.destinations().map(\.0); keyboards = wire.listen(); aim() }
    private func aim() { wire.aim(playing?.id); changed() }
}

struct MIDIView: View {
    @EnvironmentObject var midi: MIDIDevices
    @Environment(\.dismiss) private var dismiss
    @State private var bluetooth = false
    var body: some View {
        Pages {
            Form {
                Section {
                    line("Built-in synthesizer", nil)
                    ForEach(midi.places) { line($0.name, $0) }
                    if let away = midi.chosen, midi.playing == nil { line(away.name, away, note: "not connected: the synthesizer plays") }
                } header: { Text("MIDI plays on") } footer: { Text("When a device is unplugged the synthesizer takes over until it is back.") }
                Section { Text(midi.keyboards == 0 ? "None connected" : midi.keyboards == 1 ? "1 connected" : "\(midi.keyboards) connected") } header: { Text("MIDI keyboards") }
                    footer: { Text("Every connected keyboard plays into the DOS program. Connect one before you start it: programs look once.") }
                Section { Button("Bluetooth MIDI devices") { bluetooth = true } }
            }
            .navigationTitle("MIDI").navigationBarTitleDisplayMode(.inline)
            .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } } }
            .sheet(isPresented: $bluetooth) { Bluetooth() }
        }
    }
    private func line(_ name: String, _ p: MIDIPlace?, note: String? = nil) -> some View {
        Button { midi.choose(p) } label: {
            HStack {
                VStack(alignment: .leading) { Text(name).foregroundStyle(.primary); if let note { Text(note).font(.caption).foregroundStyle(.secondary) } }
                Spacer(); if midi.chosen == p { Image(systemName: "checkmark") }
            }
        }
        .accessibilityAddTraits(midi.chosen == p ? .isSelected : [])
    }
    private struct Bluetooth: UIViewControllerRepresentable {       // the system's own page
        func makeUIViewController(context: Context) -> UINavigationController { UINavigationController(rootViewController: CABTMIDICentralViewController()) }
        func updateUIViewController(_ v: UINavigationController, context: Context) {}
    }
}
