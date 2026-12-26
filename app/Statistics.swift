// What each program's runs came to, on this device: how often, how long, how much of the processor, and whether sound, heat or the battery suffered. Shown in the
// program's options, kept on the device under the name its options have. Foundation only; the panel is in Options.swift.
import Foundation

struct Statistics: Codable, Equatable {
    /// One run, as the report ends with it.
    struct Run: Equatable {
        var seconds = 0.0, load = 0, highest = 0, mips = 0, strained = 0, heat = 0, crashed = false, speed = ""
        var batteryUsed = 0, batterySeconds = 0.0          // percent, while it was on its battery
    }
    var runs = 0, seconds = 0.0, longest = 0.0
    var first: Date?, last: Date?
    var loadSeconds = 0.0, highest = 0, mipsSeconds = 0.0, measured = 0.0       // weighted by time: load times seconds, and the seconds
    var strained = 0, hottest = 0, crashes = 0
    var batteryUsed = 0, batterySeconds = 0.0
    var bySpeed: [String: Double] = [:]                 // seconds at each speed
    var alone = 0, aloneSeconds = 0.0                   // the testing build's runs without a person: only counted

    var load: Int? { measured >= 1 ? Int((loadSeconds / measured).rounded()) : nil }
    var mips: Int? { measured >= 1 ? Int((mipsSeconds / measured).rounded()) : nil }
    var average: Double { runs > 0 ? seconds / Double(runs) : 0 }
    /// Percent an hour; nil until there is enough to go by: the battery is told in steps of a percent, or of five.
    var battery: Int? { batterySeconds >= 900 && batteryUsed >= 2 ? Int((Double(batteryUsed) / batterySeconds * 3600).rounded()) : nil }
    var usualSpeed: String? { bySpeed.max { ($0.value, $1.key) < ($1.value, $0.key) }?.key }

    mutating func add(_ r: Run, alone by: Bool = false, at now: Date = Date()) {
        let t = max(0, r.seconds)
        if by { alone += 1; aloneSeconds += t; return }
        runs += 1; seconds += t; longest = max(longest, t); first = first ?? now; last = now
        if t >= 5 { loadSeconds += Double(r.load) * t; mipsSeconds += Double(r.mips) * t; measured += t }     // shorter ones are all starting
        highest = max(highest, r.highest); strained += r.strained; hottest = max(hottest, r.heat); if r.crashed { crashes += 1 }
        batteryUsed += max(0, r.batteryUsed); batterySeconds += r.batterySeconds; if !r.speed.isEmpty { bySpeed[r.speed, default: 0] += t }
    }
    /// "1 h 05 min", "3 min 20 s", "12 s".
    static func time(_ s: Double) -> String {
        let n = Int(s.rounded()); return n >= 3600 ? "\(n / 3600) h \(String(format: "%02d", n % 3600 / 60)) min" : n >= 60 ? "\(n / 60) min \(n % 60) s" : "\(n) s"
    }

    static func of(_ key: String, in d: UserDefaults = .standard) -> Statistics { d.data(forKey: "statistics." + key).flatMap { try? JSONDecoder().decode(Statistics.self, from: $0) } ?? Statistics() }
    static func add(_ r: Run, to key: String, alone: Bool = false, in d: UserDefaults = .standard) { var s = of(key, in: d); s.add(r, alone: alone); d.set(try? JSONEncoder().encode(s), forKey: "statistics." + key) }
    static func forget(_ key: String, in d: UserDefaults = .standard) { d.removeObject(forKey: "statistics." + key) }
}
extension Statistics {
    // what an older version kept lacks what came later: that begins at nothing, and the rest stays
    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self); self.init()
        func get<T: Decodable>(_ k: CodingKeys, _ or: T) throws -> T { try c.decodeIfPresent(T.self, forKey: k) ?? or }
        runs = try get(.runs, 0); seconds = try get(.seconds, 0); longest = try get(.longest, 0); first = try c.decodeIfPresent(Date.self, forKey: .first); last = try c.decodeIfPresent(Date.self, forKey: .last)
        loadSeconds = try get(.loadSeconds, 0); highest = try get(.highest, 0); mipsSeconds = try get(.mipsSeconds, 0); measured = try get(.measured, 0)
        strained = try get(.strained, 0); hottest = try get(.hottest, 0); crashes = try get(.crashes, 0); batteryUsed = try get(.batteryUsed, 0); batterySeconds = try get(.batterySeconds, 0)
        bySpeed = try get(.bySpeed, [:]); alone = try get(.alone, 0); aloneSeconds = try get(.aloneSeconds, 0)
    }
}
