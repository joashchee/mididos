// Unpacking onto C:, as the app does it. Arguments: tests/archives, an empty folder, and the archives that come with the app, if any.
import Foundation
@main struct Tests {
    static func main() throws {
        let from = URL(fileURLWithPath: CommandLine.arguments[1]), home = URL(fileURLWithPath: CommandLine.arguments[2]), f = FileManager.default
        var s = Unpacker(c: home.appendingPathComponent("DOSBOOT"), work: home.appendingPathComponent("work")); var failed = 0
        func data(_ n: String) -> Data { try! Data(contentsOf: from.appendingPathComponent(n)) }
        func check(_ what: String, _ ok: Bool) { print((ok ? "PASS " : "FAIL ") + what); if !ok { failed += 1 } }
        func text(_ p: String) -> String? { try? String(contentsOf: s.c.appendingPathComponent(p), encoding: .utf8) }
        func tree() -> [String] { (f.enumerator(atPath: home.path)?.allObjects as? [String] ?? []).sorted() }
        func said(_ job: () throws -> Void) -> String { do { try job(); return "" } catch let e as Unpacker.Exists { return "there: " + e.folder } catch { return error.localizedDescription } }
        for n in ["ARJ1.ARJ", "LH5.LZH", "ZOO1.ZOO", "PAK.ARC"] {
            let u = try s.unpack(data(n), name: n)
            check("\(n): its folder, its files and its program", u.folder == String(n.dropLast(4)) && u.files >= 7 && u.programs == ["PLAY.COM"] && u.best == "PLAY.COM" && f.fileExists(atPath: s.c.appendingPathComponent(u.folder + "/WORDS.TXT").path))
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
        check("one folder in it is the folder: \(z.folder), \(z.programs)", z.folder == "PLAYER" && z.programs == ["PLAY.EXE", "SETUP.EXE", "TOOLS/A long name.exe"] && z.best == "PLAY.EXE" && text("PLAYER/readme first.txt") == "hello")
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
        // which program is the one to start
        func pack(_ folder: String, _ all: [String: Any]) -> Unpacker.Unpacked {
            let home = s.c.appendingPathComponent(folder); try? f.removeItem(at: home)
            for (n, what) in all {
                let to = home.appendingPathComponent(n); try! f.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
                try! (what as? String).map { Data($0.utf8) }.or(Data(count: what as? Int ?? 0)).write(to: to)
            }
            return s.look(folder)
        }
        check("the program and not its installer", pack("GAME", ["SETUP.EXE": 90000, "INSTALL.EXE": 200000, "PLAYER.EXE": 60000, "DOS4GW.EXE": 260000]).best == "PLAYER.EXE")
        check("the one called as its folder, though not the largest", pack("TUNES", ["EDITOR.EXE": 200000, "TUNES.COM": 9000]).best == "TUNES.COM")
        check("the largest when no name helps", pack("XYZ", ["ONE.EXE": 20000, "TWO.EXE": 400000]).best == "TWO.EXE")
        check("a batch file that starts it", pack("QUEST", ["START.BAT": "@echo off\r\ncd data\r\nmain.exe -s220\r\n", "MAIN.EXE": 90000, "SOUND.EXE": 60000]).best == "START.BAT")
        check("not one that installs, or only shows a text", pack("QUEST2", ["GO.BAT": "md c:\\quest\r\ncopy *.* c:\\quest\r\nmain\r\n", "START.BAT": "type readme.txt\r\n", "MAIN.EXE": 90000]).best == "MAIN.EXE")
        check("one at the top before one in a folder", pack("APP", ["PLAY.EXE": 30000, "TOOLS/CONVERT.EXE": 300000]).best == "PLAY.EXE")
        check("an installer when there is nothing else", pack("THING", ["INSTALL.EXE": 90000, "DATA.1": 300000]).best == "INSTALL.EXE" && Guess.installs("X/INSTALL.EXE") && Guess.installs("IESINSTL.EXE") && !Guess.installs("INSTRUCT.EXE") && !Guess.installs("SETUP.EXE"))
        var windows = Data(count: 256); windows[0] = 0x4D; windows[1] = 0x5A; windows[60] = 128; windows[128] = 0x4E; windows[129] = 0x45; windows[128 + 54] = 2
        _ = pack("BOTH", ["DOSPLAY.EXE": 20000]); try windows.write(to: s.c.appendingPathComponent("BOTH/BOTH.EXE")); check("not one for Windows", s.look("BOTH").best == "DOSPLAY.EXE")
        check("nothing to start", pack("TEXTS", ["A.TXT": "x"]).best == nil)
        // the look-up list
        let list = Known.read(try String(contentsOfFile: "known/programs.tsv", encoding: .utf8)), rows = try String(contentsOfFile: "known/programs.tsv", encoding: .utf8).split(separator: "\n").filter { !$0.hasPrefix("#") }.count - 1
        check("the list: \(list.count) programs, each row right", list.count == rows && list.count > 50 && list.allSatisfy { k in ["", "full", "pentium", "fast486", "slow486", "pc386", "pc286", "xt"].contains(k.speed) && k.name.count <= AddedProgram.longest
            && (k.files + [k.start] + k.also.map(\.file)).allSatisfy { $0 == $0.uppercased() && $0.filter { $0 == "*" }.count <= 1 } && Guess.kinds.contains((k.start as NSString).pathExtension.lowercased()) && k.also.allSatisfy { $0.name.count <= AddedProgram.longest } })
        s.known = list
        let doom = pack("SHARE", ["GAMES/doom.exe": 90000, "GAMES/Doom1.wad": 10, "GAMES/setup.exe": 9000, "OTHER.EXE": 900000])
        check("a known one is found by its files, with its sound setup", doom.best == "GAMES/doom.exe" && doom.known?.known.name == "Doom" && doom.known?.extras.map(\.program) == ["GAMES/setup.exe"])
        check("not by the program's name alone", pack("SHARE", ["DOOM.EXE": 9000]).known == nil && pack("SHARE", ["DOOM.EXE": 9000, "SUB/DOOM1.WAD": 9]).known == nil)
        check("two with one name are told apart", pack("NC", ["NC.EXE": 9, "CHORDS.CFG": 9]).known?.known.name == "Nut Chords" && pack("NC", ["NC.EXE": 9, "NCMAIN.EXE": 9]).known?.known.name == "Norton Commander")
        // what an installer brought
        let a = ["ZIPPED": Set(["INSTALL.EXE"]), "OLD": Set(["X.EXE"])]
        check("new folders with programs, and what an installer put beside itself", Unpacker.brought(a, ["ZIPPED": ["INSTALL.EXE", "GAME.EXE"], "OLD": ["X.EXE", "Y.EXE"], "NEW": ["N.EXE"], "TEXT": []], home: "zipped") == ["NEW", "ZIPPED"]
            && Unpacker.brought(a, ["ZIPPED": ["INSTALL.EXE", "GAME.EXE"], "OLD": ["X.EXE"]], home: nil) == [] && s.folders()["NC"] == ["NC.EXE", "NCMAIN.EXE"])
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
            check("\(name) comes with the app: C:\\\(u.folder), \(u.files) files, \(u.best ?? "") in the list", u.folder == own && u.best == own + ".EXE" && text(own + "/LICENCES.TXT") != nil)
            try "mine".write(to: s.c.appendingPathComponent(own + "/MY.SAV"), atomically: false, encoding: .utf8)
            check("and an update keeps what is the person's", try s.unpack(d, name: name, taken: .replace).folder == own && text(own + "/MY.SAV") == "mine")
        }
        exit(failed == 0 ? 0 : 1)
    }
}
private extension Optional { func or(_ other: Wrapped) -> Wrapped { self ?? other } }
