// The look-up list of well-known DOS programs (known/programs.tsv): recognised by their files, each with its name, the program to start and what is good to know.
// Foundation only, so that tests/install_test.swift runs it on a computer.
import Foundation

struct Known: Equatable {
    let name: String, files: [String], start: String, also: [Extra], speed: String, tip: String, tried: Bool, panel: String
    struct Extra: Equatable { let file: String, name: String }
    struct Match { let known: Known, program: String, extras: [(program: String, name: String)] }          // programs: below the folder looked in, with /

    static func read(_ tsv: String) -> [Known] {
        tsv.split(whereSeparator: \.isNewline).filter { !$0.hasPrefix("#") && !$0.hasPrefix("name\t") }.compactMap { l in
            let c = l.split(separator: "\t", omittingEmptySubsequences: false).map(String.init); guard c.count == 8, !c[0].isEmpty, !c[1].isEmpty else { return nil }
            let files = c[1].split(separator: ",").map(String.init)
            let also = c[3].split(separator: ";").compactMap { e -> Extra? in let p = e.split(separator: "=", maxSplits: 1).map(String.init); return p.count == 2 ? Extra(file: p[0], name: p[1]) : nil }
            return Known(name: c[0], files: files, start: c[2].isEmpty ? files[0] : c[2], also: also, speed: c[4], tip: c[5], tried: c[6] == "tried", panel: c[7])
        }
    }
    /// The one these files are. The most files recognised wins, then the one nearest the top.
    static func find(_ all: [Known], in files: [String]) -> Match? {
        let real = Dictionary(files.map { ($0.uppercased(), $0) }, uniquingKeysWith: { a, _ in a })
        var best: (Match, Int, Int)?
        for upper in real.keys.sorted() {
            let parts = upper.split(separator: "/", omittingEmptySubsequences: false), at = parts.dropLast().map { $0 + "/" }.joined(), depth = parts.count
            for k in all where k.files[0] == parts.last! {
                let others = k.files.dropFirst().allSatisfy { w in real.keys.contains { $0 != upper && $0.hasPrefix(at) && like($0.dropFirst(at.count), w) } }
                guard others, let start = real[at + k.start] else { continue }
                if let b = best, (k.files.count, -depth) <= (b.1, -b.2) { continue }
                best = (Match(known: k, program: start, extras: k.also.compactMap { e in real[at + e.file].map { ($0, e.name) } }), k.files.count, depth)
            }
        }
        return best?.0
    }
    /// A name against one with at most one *; the * never stands for a folder.
    static func like(_ name: Substring, _ wanted: String) -> Bool {
        guard let star = wanted.firstIndex(of: "*") else { return name == wanted }
        let a = wanted[..<star], b = wanted[wanted.index(after: star)...]
        return name.count >= a.count + b.count && name.hasPrefix(a) && name.hasSuffix(b) && !name.contains("/")
    }
}
