// The installer against good bundles and bad ones, made by tests/make_bundles.py. Arguments: the folder with them.
import Foundation
@main struct Tests {
    static func main() throws {
        let from = URL(fileURLWithPath: CommandLine.arguments[1]), home = from.appendingPathComponent("home"), f = FileManager.default
        try? f.removeItem(at: home)
        let s = BundleStore(c: home.appendingPathComponent("DOSBOOT"), records: home.appendingPathComponent("records")); var failed = 0
        func data(_ n: String) -> Data { try! Data(contentsOf: from.appendingPathComponent(n + ".mDOS")) }
        func check(_ what: String, _ ok: Bool) { print((ok ? "PASS " : "FAIL ") + what); if !ok { failed += 1 } }
        func text(_ p: String) -> String? { try? String(contentsOf: s.c.appendingPathComponent(p), encoding: .utf8) }
        func tree() -> [String] { (f.enumerator(atPath: home.path)?.allObjects as? [String] ?? []).sorted() }
        try s.install(data("one"))
        check("installs", text("PLAYER/PLAY.COM") == "one" && text("PLAYER/DOCS/A.TXT") == "a" && s.installed().map(\.version) == ["1.0"])
        try "mine".write(to: s.c.appendingPathComponent("PLAYER/SONG.SAV"), atomically: false, encoding: .utf8)
        try "changed".write(to: s.c.appendingPathComponent("PLAYER/SET.CFG"), atomically: false, encoding: .utf8)
        try s.install(data("one-b"))
        check("an update keeps settings that only the person changed", text("PLAYER/PLAY.COM") == "one b" && text("PLAYER/SET.CFG") == "changed")
        try s.install(data("two"))
        check("updates", text("PLAYER/PLAY.COM") == "two" && s.installed().map(\.version) == ["1.10"])
        check("an update leaves the person's files", text("PLAYER/SONG.SAV") == "mine" && text("PLAYER/SET.CFG") == "changed")
        check("an update takes away what is no longer listed", !f.fileExists(atPath: s.c.appendingPathComponent("PLAYER/DOCS").path))
        for bad in try f.contentsOfDirectory(atPath: from.path).sorted() where bad.hasPrefix("bad-") {
            let before = tree(), name = String(bad.dropLast(5)); var said = ""
            do { try s.install(data(name)) } catch { said = error.localizedDescription }
            check("refused: \(name): \(said)", !said.isEmpty && tree() == before)
        }
        try f.createDirectory(at: s.c.appendingPathComponent("OTHER"), withIntermediateDirectories: true)
        check("a folder that is not ours is left alone", (try? s.install(data("other"))) == nil)
        try f.removeItem(at: s.c.appendingPathComponent("OTHER")); try s.install(data("other"))
        try f.removeItem(at: s.c.appendingPathComponent("OTHER")); try f.createSymbolicLink(at: s.c.appendingPathComponent("OTHER"), withDestinationURL: from)
        check("a link is not followed", (try? s.install(data("other"))) == nil && !f.fileExists(atPath: from.appendingPathComponent("PLAY.COM").path))
        try s.remove("com.example.player")
        check("removing leaves the person's files", !f.fileExists(atPath: s.c.appendingPathComponent("PLAYER/PLAY.COM").path) && text("PLAYER/SONG.SAV") == "mine" && s.installed().count == 1)
        try s.install(data("two"))
        check("and it can be installed anew beside them", text("PLAYER/PLAY.COM") == "two" && text("PLAYER/SONG.SAV") == "mine")
        exit(failed == 0 ? 0 : 1)
    }
}
