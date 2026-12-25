// A program in the list, as it is kept, and what it is called there. Foundation only, so that tests/install_test.swift runs it on a computer.
import Foundation

struct AddedProgram: Codable, Equatable {
    let path: String                                        // in DOS
    let bookmark: Data?                                     // of the folder outside that is C:
    var name: String? = nil                                 // the person's own for it
    static let longest = 40

    func sameProgram(as b: AddedProgram) -> Bool { path == b.path && bookmark == b.bookmark }
    /// The person's name for it, or the file's without folder and extension. `file`: its name outside DOS, which may be a longer one.
    func title(file: String?) -> String { name ?? Self.plain(file ?? String(path.split(separator: "\\").last ?? "")) }
    static func plain(_ file: String) -> String {
        let stem = (file as NSString).deletingPathExtension
        return (stem.isEmpty ? file : stem).uppercased()
    }
    /// What was typed as a name; nil when that is nothing.
    static func tidy(_ typed: String) -> String? {
        let s = String(typed.trimmingCharacters(in: .whitespacesAndNewlines).prefix(longest)); return s.isEmpty ? nil : s
    }
}
