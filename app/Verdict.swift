// What a run says about the device: too much work for it, a program that never rests, or nothing. Foundation only, so that tests/install_test.swift runs it on a computer.
import Foundation

struct Verdict {
    struct Second { let load: Int, rested: Int, sound: Int, lost: Int }       // percent of a core: the machine's thread, its rests, the sound thread; sound blocks late or skipped
    enum Finding { case fine, trouble, restless }
    private(set) var seconds: [Second] = []
    mutating func add(_ s: Second) { seconds.append(s) }

    private var settled: ArraySlice<Second> { seconds.dropFirst(3) }          // starting is no measure
    private static func middle(_ x: [Int]) -> Int { let s = x.sorted(); return s.isEmpty ? 0 : s[s.count / 2] }
    var load: Int { Self.middle(settled.map(\.load)) }
    var highest: Int { settled.map(\.load).max() ?? 0 }
    var rested: Int { Self.middle(settled.map(\.rested)) }
    /// Seconds that lost sound while there was much to do. Lost sound alone says nothing: the system skips blocks too, for a call, headphones, or another app in front.
    var strained: Int { settled.filter { $0.lost > 0 && ($0.load >= 80 || $0.sound >= 50) }.count }
    var finding: Finding {
        guard seconds.count > 10 else { return .fine }
        if strained >= 3 || load > 92 && rested > 2 { return .trouble }
        return load > 80 && rested <= 2 ? .restless : .fine
    }
}
