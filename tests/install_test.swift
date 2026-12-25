// Unpacking onto C:, as the app does it. Arguments: tests/archives, an empty folder, and the archives that come with the app, if any.
import Foundation
@main struct Tests {
    static func main() throws {
        let from = URL(fileURLWithPath: CommandLine.arguments[1]), home = URL(fileURLWithPath: CommandLine.arguments[2]), f = FileManager.default
        let s = Unpacker(c: home.appendingPathComponent("DOSBOOT"), work: home.appendingPathComponent("work")); var failed = 0
        func data(_ n: String) -> Data { try! Data(contentsOf: from.appendingPathComponent(n)) }
        func check(_ what: String, _ ok: Bool) { print((ok ? "PASS " : "FAIL ") + what); if !ok { failed += 1 } }
        func text(_ p: String) -> String? { try? String(contentsOf: s.c.appendingPathComponent(p), encoding: .utf8) }
        func tree() -> [String] { (f.enumerator(atPath: home.path)?.allObjects as? [String] ?? []).sorted() }
        func said(_ job: () throws -> Void) -> String { do { try job(); return "" } catch let e as Unpacker.Exists { return "there: " + e.folder } catch { return error.localizedDescription } }
        for n in ["ARJ1.ARJ", "LH5.LZH", "ZOO1.ZOO", "PAK.ARC"] {
            let u = try s.unpack(data(n), name: n)
            check("\(n): its folder, its files and its program", u.folder == String(n.dropLast(4)) && u.files >= 7 && u.programs == ["PLAY.COM"] && Unpacker.likely(u) == ["PLAY.COM"] && f.fileExists(atPath: s.c.appendingPathComponent(u.folder + "/WORDS.TXT").path))
        }
        check("a folder in it", text("ARJ1/SUB/ONE.TXT") == "one" && text("ZOO1/SUB/ONE.TXT") == "one")
        let day = try f.attributesOfItem(atPath: s.c.appendingPathComponent("ARJ1/PLAY.COM").path)[.modificationDate] as! Date
        check("the files' own dates", Calendar(identifier: .gregorian).component(.year, from: day) == 2026)
        try "mine".write(to: s.c.appendingPathComponent("ARJ1/SONG.SAV"), atomically: false, encoding: .utf8)
        try "changed".write(to: s.c.appendingPathComponent("ARJ1/SUB/ONE.TXT"), atomically: false, encoding: .utf8)
        let before = tree()
        check("a folder that is there is asked about, and nothing written", said { _ = try s.unpack(data("ARJ1.ARJ"), name: "arj1.arj") } == "there: ARJ1" && tree() == before)
        check("beside it", try s.unpack(data("ARJ1.ARJ"), name: "ARJ1.ARJ", taken: .beside).folder == "ARJ12" && text("ARJ1/SUB/ONE.TXT") == "changed")
        check("over it: its files are new, the person's stay", try s.unpack(data("ARJ1.ARJ"), name: "ARJ1.ARJ", taken: .replace).folder == "ARJ1" && text("ARJ1/SUB/ONE.TXT") == "one" && text("ARJ1/SONG.SAV") == "mine")
        // a zip: one folder with everything in it, long and small names
        func zip(_ n: String) -> Data { try! Data(contentsOf: home.appendingPathComponent(n)) }
        let z = try s.unpack(zip("one.zip"), name: "download (3).zip")
        check("one folder in it is the folder: \(z.folder), \(z.programs)", z.folder == "PLAYER" && z.programs == ["PLAY.EXE", "SETUP.EXE", "TOOLS/A long name.exe"] && Unpacker.likely(z) == ["PLAY.EXE"] && text("PLAYER/readme first.txt") == "hello")
        check("a name for the folder", Unpacker.folder(for: "My Player v1.2.zip") == "MY_PLAYE" && Unpacker.folder(for: "con.zip") == "PROGRAM" && Unpacker.folder(for: "日本.lzh") == "PROGRAM")
        let now = tree()
        for (n, name) in [("up.zip", "leads out of its folder"), ("aux.zip", "a device's name"), ("text.zip", "no archive"), ("cut.zip", "cut short"), ("wrong.zip", "a wrong checksum")] {
            let why = said { _ = try s.unpack(zip(n), name: "new.zip", taken: .beside) }; check("refused: \(name): \(why)", !why.isEmpty && tree() == now)
        }
        let why = said { _ = try s.unpack(data("ARJLOCK.ARJ"), name: "x.arj") }; check("refused: \(why)", why.contains("password") && tree() == now)
        try f.removeItem(at: s.c.appendingPathComponent("ZOO1")); try f.createSymbolicLink(at: s.c.appendingPathComponent("ZOO1"), withDestinationURL: home.appendingPathComponent("work"))
        check("a link is not followed", !said { _ = try s.unpack(data("ZOO1.ZOO"), name: "ZOO1.ZOO", taken: .replace) }.isEmpty && !f.fileExists(atPath: home.appendingPathComponent("work/PLAY.COM").path))
        for n in ["LH5.LZH", "ARJ1.ARJ", "PAK.ARC"] { var d = Data("MZ".utf8) + Data(count: 1500); d.append(data(n)); check("\(n) behind a program", Unpacker.unpacksItself(d) && !Unpacker.unpacksItself(data(n))) }
        check("a plain program is none", !Unpacker.unpacksItself(Data("MZ".utf8) + Data((0..<60000).map { UInt8(truncatingIfNeeded: $0 &* 2654435761 >> 13) })))
        // what is said after a run: 60 seconds, some of them with sound lost
        func run(_ load: Int, rested: Int = 60, sound: Int = 1, lost: [Int: Int] = [:], seconds: Int = 60) -> Verdict.Finding {
            var v = Verdict(); for s in 0..<seconds { v.add(.init(load: load, rested: rested, sound: sound, lost: lost[s] ?? 0)) }; return v.finding
        }
        check("sound skipped by the system with little to do is no trouble", run(5, lost: [20: 40]) == .fine && run(5, lost: [10: 2, 20: 9, 30: 1, 40: 5]) == .fine)
        check("nor is a hold-up or two with much to do, or at the start", run(85, lost: [20: 9, 30: 9]) == .fine && run(85, lost: [0: 9, 1: 9, 2: 9]) == .fine)
        check("sound lost again and again with much to do is", run(85, lost: [20: 1, 30: 1, 40: 1]) == .trouble && run(20, sound: 70, lost: [20: 1, 30: 1, 40: 1]) == .trouble)
        check("so is a full load; one that never rests is told apart", run(96, rested: 4) == .trouble && run(99, rested: 0) == .restless && run(99, rested: 0, lost: [30: 6]) == .restless && run(99, seconds: 8) == .fine)
        // the list's names, and a list kept by the app before it had them
        let old = try JSONDecoder().decode([AddedProgram].self, from: Data(#"[{"title":"DOSMUSIC\\DOSMUSIC.EXE","path":"C:\\DOSMUSIC\\DOSMUSIC.EXE"},{"title":"A.B.COM","path":"C:\\AB~1.COM","bookmark":"AAEC"}]"#.utf8))
        check("an older list is read", old.count == 2 && old[0].path == "C:\\DOSMUSIC\\DOSMUSIC.EXE" && old[1].bookmark == Data([0, 1, 2]) && old[0].name == nil)
        check("the file's name alone", old[0].title(file: "DOSMUSIC.EXE") == "DOSMUSIC" && old[0].title(file: nil) == "DOSMUSIC" && old[1].title(file: "My player v1.2.com") == "MY PLAYER V1.2" && AddedProgram(path: "C:\\X", bookmark: nil).title(file: nil) == "X")
        var mine = old[0]; mine.name = AddedProgram.tidy("  My tune ")
        let again = try JSONDecoder().decode(AddedProgram.self, from: JSONEncoder().encode(mine))
        check("the person's own name, kept; the program is the same one", again.title(file: "DOSMUSIC.EXE") == "My tune" && again.sameProgram(as: old[0]) && !old[0].sameProgram(as: old[1]))
        check("nothing typed gives the file's name back", AddedProgram.tidy(" \n") == nil && AddedProgram.tidy(String(repeating: "x", count: 99))?.count == AddedProgram.longest)
        for n in CommandLine.arguments.dropFirst(3) {
            let file = URL(fileURLWithPath: n), name = file.lastPathComponent, own = String(name.dropLast(4)), d = try Data(contentsOf: file)
            let u = try s.unpack(d, name: name, taken: .beside)
            check("\(name) comes with the app: C:\\\(u.folder), \(u.files) files, \(Unpacker.likely(u).sorted()) in the list", u.folder == own && Unpacker.likely(u) == [own + ".EXE"] && text(own + "/LICENCES.TXT") != nil)
            try "mine".write(to: s.c.appendingPathComponent(own + "/MY.SAV"), atomically: false, encoding: .utf8)
            check("and an update keeps what is the person's", try s.unpack(d, name: name, taken: .replace).folder == own && text(own + "/MY.SAV") == "mine")
        }
        exit(failed == 0 ? 0 : 1)
    }
}
