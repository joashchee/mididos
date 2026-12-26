// The testing build's list of programs to try, each with what to look for: TESTS.tsv in the folder MIDIDOS_TESTING names (scripts/build-app.sh);
// and the plan by which all of them are run without a person, for figures. Only the testing build is compiled with MIDIDOS_TESTING; in any other this
// file is empty. Foundation only, so that tests/trials_test.swift runs it on a computer.
#if MIDIDOS_TESTING
import Foundation

struct Trial: Equatable {
    let folder: String, title: String, program: String, arguments: String, speed: String, check: String
    var keys = ""                                       // what a person would press to get it going, for the runs without one: KeyScript
    var path: String { "C:\\\(folder)\\\(program)" }
    static func read(_ tsv: String) -> [Trial] {
        tsv.split(whereSeparator: \.isNewline).compactMap { l in
            let c = l.split(separator: "\t", omittingEmptySubsequences: false).map(String.init)
            return c.count == 6 || c.count == 7 ? Trial(folder: c[0], title: c[1], program: c[2], arguments: c[3], speed: c[4], check: c[5], keys: c.count == 7 ? c[6] : "") : nil
        }
    }
    static let home = Bundle.main.url(forResource: "Testing", withExtension: nil)
    static let all = home.flatMap { try? String(contentsOf: $0.appendingPathComponent("TESTS.tsv"), encoding: .utf8) }.map(read) ?? []
}

/// Keys by themselves: scan codes with a space between, as the test runner on a computer takes them. "1C,3 1D+26 1C": Enter, three seconds, Ctrl and L, half a second, Enter.
/// "/8" as the first begins after 8 seconds and not after 4.
enum KeyScript {
    struct Press: Equatable { let time: Double, code: Int32, down: Bool }
    static func read(_ s: String) -> [Press] {
        var at = 4.0, all: [Press] = []
        for word in s.split(separator: " ") {
            if word.hasPrefix("/") { at = Double(word.dropFirst()) ?? at; continue }
            let part = word.split(separator: ",", maxSplits: 1), codes = part[0].split(separator: "+").compactMap { Int32($0, radix: 16) }
            guard !codes.isEmpty, codes.count == part[0].split(separator: "+").count else { continue }
            for (i, c) in codes.enumerated() { all.append(.init(time: at + Double(i) * 0.1, code: c, down: true)) }           // a person presses Ctrl first
            let up = at + Double(codes.count - 1) * 0.1 + 0.15
            for c in codes.reversed() { all.append(.init(time: up, code: c, down: false)) }
            at += part.count == 2 ? Double(part[1]) ?? 0.5 : 0.5
        }
        return all.enumerated().sorted { ($0.element.time, $0.offset) < ($1.element.time, $1.offset) }.map(\.element)
    }
}

/// Every program once as it is set up, or at each of five speeds. Kept in a file before each run, so that one that ends the app is known and the rest go on.
struct Plan: Codable, Equatable {
    enum Kind: String, Codable, CaseIterable { case once, speeds }
    struct Run: Codable, Equatable { let trial: Int, speed: String }
    static let speeds = ["full", "pentium", "fast486", "slow486", "pc386"], seconds = 25.0
    let id: String, kind: Kind, runs: [Run]
    var next = 0                                        // the run that is on, or comes
    var began = false                                   // it was begun and its end not seen
    init(id: String, kind: Kind, trials: [Trial]) {
        self.id = id; self.kind = kind
        runs = trials.indices.flatMap { i -> [Run] in
            let own = trials[i].speed.isEmpty ? "full" : trials[i].speed
            return kind == .once ? [Run(trial: i, speed: own)] : ([own] + Plan.speeds.filter { $0 != own }).map { Run(trial: i, speed: $0) }
        }
    }
    var now: Run? { next < runs.count ? runs[next] : nil }
    var minutes: Int { minutes(runs.count) }
    var left: Int { minutes(runs.count - next) }
    private func minutes(_ n: Int) -> Int { Int((Double(n) * (Plan.seconds + 6) / 60).rounded(.up)) }
    mutating func start() { began = true }
    mutating func done() { began = false; next += 1 }
    /// After the app was ended in the middle of a run: that one is passed over.
    mutating func resume() { if began { done() } }
}
#endif
