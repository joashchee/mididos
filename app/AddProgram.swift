// "Add DOS Program": the system's browser for an archive, which is unpacked onto C:, or an .EXE, .COM or .BAT. A program outside the app's own drives needs its whole folder, which the person then
// allows with one more tap; the folder is C: for it.
import SwiftUI
import UniformTypeIdentifiers

struct AddedProgram: Codable, Equatable { var title: String, path: String, bookmark: Data? }       // path in DOS; bookmark: of the folder outside that is C:

struct Browser: UIViewControllerRepresentable {
    let types: [UTType], start: URL?, chosen: (URL) -> Void
    func makeCoordinator() -> Coordinator { Coordinator(chosen) }
    func makeUIViewController(context: Context) -> UIDocumentPickerViewController {
        let v = UIDocumentPickerViewController(forOpeningContentTypes: types); v.directoryURL = start; v.delegate = context.coordinator; v.shouldShowFileExtensions = true
        return v
    }
    func updateUIViewController(_ v: UIDocumentPickerViewController, context: Context) {}
    final class Coordinator: NSObject, UIDocumentPickerDelegate {
        let chosen: (URL) -> Void
        init(_ f: @escaping (URL) -> Void) { chosen = f }
        func documentPicker(_ c: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) { if let u = urls.first { chosen(u) } }
    }
    static let programs: [UTType] = [.data]              // the system knows few of the old archives: what it is, is seen when it is opened
}

/// The programs in what was unpacked, to be ticked for the list.
struct FoundView: View {
    let found: Found, list: (Set<String>) -> Void
    @Environment(\.dismiss) private var dismiss
    @State private var ticked: Set<String>
    init(_ f: Found, list: @escaping (Set<String>) -> Void) { found = f; self.list = list; _ticked = State(initialValue: Unpacker.likely(f.unpacked)) }
    var body: some View {
        Pages {
            List {
                Section {
                    ForEach(found.unpacked.programs, id: \.self) { p in
                        Button { if ticked.remove(p) == nil { ticked.insert(p) } } label: {
                            HStack { Text(p.replacingOccurrences(of: "/", with: "\\")).foregroundStyle(.primary); Spacer(); if ticked.contains(p) { Image(systemName: "checkmark") } }.contentShape(Rectangle())
                        }
                        .accessibilityAddTraits(ticked.contains(p) ? .isSelected : [])
                    }
                } header: { Text("Which go in your Programs list?") } footer: { Text("\(found.unpacked.files) files are in C:\\\(found.unpacked.folder). Others can be added later with Add DOS Program.") }
            }
            .navigationTitle(found.unpacked.folder)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("None") { dismiss() } }
                ToolbarItem(placement: .confirmationAction) { Button("Add") { list(ticked); dismiss() }.disabled(ticked.isEmpty) }
            }
        }
    }
}
