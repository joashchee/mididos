// The testing build's list, keys and plan, and every build's statistics.
import Foundation
@main struct Tests {
    static func main() {
        var failed = 0
        func check(_ what: String, _ ok: Bool) { print((ok ? "PASS " : "FAIL ") + what); if !ok { failed += 1 } }
        let two = Trial.read("A\tFirst\tA.EXE\tX.MID\t\tListen\t1C,3 1D+26\nB\tSecond\tB.COM\t\tpc386\tLook\nbad line\n")
        check("the list, with keys and without", two.count == 2 && two[0].keys == "1C,3 1D+26" && two[1].keys == "" && two[1].path == "C:\\B\\B.COM")
        let k = KeyScript.read("1C,3 1D+26 E04D")
        check("keys: when, and Ctrl before the letter", k.map(\.code) == [0x1C, 0x1C, 0x1D, 0x26, 0x26, 0x1D, 0xE04D, 0xE04D] && k[0].time == 4 && k[2].time == 7 && k[3].time == 7.1 && k[6].time == 7.5)
        check("every key goes up again", Set(k.filter(\.down).map(\.code)) == Set(k.filter { !$0.down }.map(\.code)) && KeyScript.read("/15 39")[0].time == 15 && KeyScript.read("zz 39").count == 2 && KeyScript.read("").isEmpty)
        var p = Plan(id: "x", kind: .speeds, trials: two)
        check("five speeds, a program's own first", p.runs.count == 10 && p.runs[0].speed == "full" && p.runs[5] == .init(trial: 1, speed: "pc386") && Set(p.runs[5...].map(\.speed)).count == 5)
        check("each once", Plan(id: "x", kind: .once, trials: two).runs.map(\.speed) == ["full", "pc386"])
        p.start(); let kept = try! JSONEncoder().encode(p); var again = try! JSONDecoder().decode(Plan.self, from: kept); again.resume()
        check("a run that ended the app is passed over", again.next == 1 && !again.began && again.now == p.runs[1])
        var rest = p; rest.done(); rest.resume(); check("and one that ended well is not", rest.next == 1)
        var s = Statistics(); let day = Date(timeIntervalSince1970: 1e9)
        s.add(.init(seconds: 60, load: 20, highest: 50, mips: 100, strained: 0, heat: 1, speed: "full"), at: day); s.add(.init(seconds: 180, load: 40, highest: 90, mips: 200, strained: 2, heat: 0, crashed: true, speed: "pc386"), at: day + 100)
        check("statistics: times and means by time", s.runs == 2 && s.seconds == 240 && s.average == 120 && s.longest == 180 && s.load == 35 && s.mips == 175 && s.highest == 90)
        check("statistics: the rest", s.first == day && s.last == day + 100 && s.strained == 2 && s.hottest == 1 && s.crashes == 1 && s.usualSpeed == "pc386" && s.battery == nil)
        s.add(.init(seconds: 1800, load: 40, batteryUsed: 5, batterySeconds: 1800)); check("battery an hour", s.battery == 10)
        let was = s; s.add(.init(seconds: 25, load: 99), alone: true); check("runs by themselves are apart", s.alone == 1 && s.runs == was.runs && s.load == was.load)
        let d = UserDefaults(suiteName: "mididos-test-\(getpid())")!
        Statistics.add(.init(seconds: 12), to: "A.EXE", in: d); Statistics.add(.init(seconds: 8), to: "A.EXE", in: d); check("kept, by program", Statistics.of("A.EXE", in: d).runs == 2 && Statistics.of("B.EXE", in: d).runs == 0)
        Statistics.forget("A.EXE", in: d); check("and forgotten", Statistics.of("A.EXE", in: d) == Statistics()); d.removePersistentDomain(forName: "mididos-test-\(getpid())")
        check("an older version's are read", (try? JSONDecoder().decode(Statistics.self, from: Data("{\"runs\":3,\"seconds\":9}".utf8)))?.runs == 3)
        check("times in words", [12.0, 200, 3900].map(Statistics.time) == ["12 s", "3 min 20 s", "1 h 05 min"])
        exit(failed == 0 ? 0 : 1)
    }
}
