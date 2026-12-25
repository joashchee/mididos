// The testing build's list of programs to try, each with what to look for: TESTS.tsv in the folder MIDIDOS_TESTING names (scripts/build-app.sh).
// Only the testing build is compiled with MIDIDOS_TESTING; in any other this file is empty. Foundation only.
#if MIDIDOS_TESTING
import Foundation

struct Trial: Equatable {
    let folder: String, title: String, program: String, arguments: String, speed: String, check: String
    static func read(_ tsv: String) -> [Trial] {
        tsv.split(whereSeparator: \.isNewline).compactMap { l in
            let c = l.split(separator: "\t", omittingEmptySubsequences: false).map(String.init)
            return c.count == 6 ? Trial(folder: c[0], title: c[1], program: c[2], arguments: c[3], speed: c[4], check: c[5]) : nil
        }
    }
    static let home = Bundle.main.url(forResource: "Testing", withExtension: nil)
    static let all = home.flatMap { try? String(contentsOf: $0.appendingPathComponent("TESTS.tsv"), encoding: .utf8) }.map(read) ?? []
}
#endif
