// Which of an unpacked archive's programs is the one to start: what DOS programs were usually called and how they were packed. A guess; the person can choose another.
// Foundation only, so that tests/install_test.swift runs it on a computer.
import Foundation

struct Guess {
    static let kinds = ["exe", "com", "bat"]
    /// `programs`: below `home`, with /. `hints`: what the archive and its folder are called. The likeliest first.
    static func order(_ programs: [String], in home: URL, hints: [String]) -> [String] {
        let names = Dictionary(grouping: (FileManager.default.enumerator(atPath: home.path)?.allObjects as? [String] ?? []).map { $0.uppercased() }, by: { ($0 as NSString).deletingPathExtension })
        let stems = Set(programs.filter { !$0.lowercased().hasSuffix(".bat") }.map(stem)), least = programs.map(depth).min() ?? 0
        let marks = programs.map { p -> (String, Double, Int) in
            let file = home.appendingPathComponent(p), size = (try? FileManager.default.attributesOfItem(atPath: file.path)[.size] as? Int) ?? 0
            let s = stem(p), alike = hints.map { likeness(s, $0) }.max() ?? 0
            var mark = alike * 60 - Double(depth(p) - least) * 25
            if helper(s) { mark -= 100 }
            if p.lowercased().hasSuffix(".bat") {
                let does = batch(file, stems)
                mark += does.installs ? -80 : does.starts ? (["START", "RUN", "GO", "PLAY", "MAIN"].contains(s) ? 45 : alike >= 0.95 ? 25 : -20) : -60
            } else {
                mark += min(30, log2(Double(max(size, 1024)) / 1024) * 4)                       // the largest is usually the program itself
                let own = names[(p.uppercased() as NSString).deletingPathExtension] ?? []        // GAME.EXE with a GAME.CFG, a GAME.DOC
                if own.contains(where: { ["DOC", "CFG", "INI", "HLP", "DAT", "OVL", "OVR", "TXT", "MAN", "PIF", "RES"].contains(($0 as NSString).pathExtension) }) { mark += 12 }
                if forWindows(file) { mark -= 150 }
            }
            return (p, mark, size)
        }
        return marks.sorted { ($0.1, $0.2, $1.0) > ($1.1, $1.2, $0.0) }.map(\.0)
    }
    private static func depth(_ p: String) -> Int { p.filter { $0 == "/" }.count }
    private static func stem(_ p: String) -> String { ((p as NSString).lastPathComponent as NSString).deletingPathExtension.uppercased() }
    /// How much a program is called as its archive: MONKEY and MONKEY 1, BMASTER and BMAST211 most of the way.
    static func likeness(_ s: String, _ hint: String) -> Double {
        func letters(_ x: String) -> String { x.uppercased().filter { $0.isLetter || $0.isNumber } }
        func bare(_ x: String) -> String { let t = x.prefix { !$0.isNumber }; return t.count >= 2 ? String(t) : x }              // without the version
        let a = letters(s), b = letters(hint)
        if a.isEmpty || b.isEmpty { return 0 }
        if a == b { return 1 }
        if bare(a) == bare(b) { return 0.95 }
        if bare(b).count >= 4, bare(a).contains(bare(b)) { return 0.85 }                         // PCSTUDIO in STUDIO10
        let same = zip(bare(a), bare(b)).prefix { $0 == $1 }.count
        return same < 2 ? 0 : Double(same) / Double(max(min(bare(a).count, 8), min(bare(b).count, 8)))
    }
    /// What comes beside a program: its installer, its settings, its reader of texts, its extender.
    static func helper(_ s: String) -> Bool {
        ["INSTALL", "INSTAL", "UNINST", "SETUP", "SETSOUND", "SNDSET", "SOUNDSET", "CONFIG", "REGIST", "ORDER", "README", "READ_ME", "READTHIS", "MANUAL", "HELPME", "VENDOR", "UNIVBE", "PKUNZ", "PKZIP", "DOS4GW", "DOS32A", "CWSDPM", "PMODE", "DPMI"].contains { s.hasPrefix($0) }
            || ["READ", "READER", "HELP", "INST", "SETMAIN", "CATALOG", "RTM", "32RTM", "GO32", "DEICE", "UNZIP", "LHA", "ARJ", "UNARJ", "ULTRINIT", "ULTRAMID", "LOADPATS", "SHOWTEXT", "BROWSE", "LIST", "BRUN45", "BRUN40", "BRUN30", "BRUN20", "BASRUN", "EMM386", "QEMM", "FIX", "PATCH", "CRACK"].contains(s)
            || s.hasSuffix("SETUP") || s.hasSuffix("INST") || s.hasSuffix("INSTL") || s.hasSuffix("CFG")
    }
    /// An installer: what is to be started comes only when it has run.
    static func installs(_ program: String) -> Bool { let s = stem(program); return ["INSTAL", "INST"].contains { s.hasPrefix($0) } && !s.hasPrefix("INSTR") || s.hasSuffix("INSTL") }
    /// Does a batch file start one of these programs, or is it for installing?
    private static func batch(_ file: URL, _ stems: Set<String>) -> (starts: Bool, installs: Bool) {
        guard let d = try? Data(contentsOf: file).prefix(16384) else { return (false, false) }
        var starts = false, installs = false
        for line in String(decoding: d, as: UTF8.self).uppercased().split(whereSeparator: \.isNewline) {
            var words = line.split(whereSeparator: { " \t@,;=<>|".contains($0) }).map(String.init)
            while let w = words.first, ["CALL", "LH", "LOADHIGH"].contains(w) { words.removeFirst() }
            guard let w = words.first, !["REM", "ECHO", "CLS"].contains(w), !w.hasPrefix(":") else { continue }
            if ["COPY", "XCOPY", "MD", "MKDIR", "PKUNZIP", "LHA", "ARJ", "FORMAT", "DEL", "ERASE"].contains(w) { installs = true }
            let s = stem(w.replacingOccurrences(of: "\\", with: "/")); if stems.contains(s), !helper(s) { starts = true }
        }
        return (starts, installs)
    }
    /// Windows programs only print a line in DOS.
    private static func forWindows(_ file: URL) -> Bool {
        guard let h = try? FileHandle(forReadingFrom: file), let d = try? h.read(upToCount: 64), d.count == 64, d[0] == 0x4D, d[1] == 0x5A else { return false }
        defer { try? h.close() }
        let at = UInt64(d[60]) | UInt64(d[61]) << 8 | UInt64(d[62]) << 16 | UInt64(d[63]) << 24
        guard at >= 64, (try? h.seek(toOffset: at)) != nil, let n = try? h.read(upToCount: 96), n.count >= 64 else { return false }
        if n[0] == 0x4E, n[1] == 0x45 { return n[54] == 2 || n[54] == 4 }
        return n[0] == 0x50 && n[1] == 0x45 && n[2] == 0 && n[3] == 0 && n.count > 93 && (n[92] == 2 || n[92] == 3)
    }
}
