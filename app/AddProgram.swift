// "Add DOS Program": the system's browser for an .EXE, .COM or .BAT. One outside the app's own drives needs its whole folder, which the person then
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
    static let programs: [UTType] = ["exe", "com", "bat"].compactMap { UTType(filenameExtension: $0) } + [.mdos]
}
