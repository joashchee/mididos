// SPDX-License-Identifier: GPL-2.0-or-later
// Tests the Apple app's drives (host/apple/App/Drives.swift): the names of the folders on C:. Run by tests/test_drives.sh.
import Foundation

let drives = Drives(in: URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true))
try drives.make(); try drives.make()            // a second start changes nothing
var failed = false
func check(_ zip: String, _ wanted: String) throws {
    let folder = drives.free(for: zip)
    print(folder.lastPathComponent == wanted ? "ok   \(zip) -> \(wanted)" : "FAIL \(zip) -> \(folder.lastPathComponent), not \(wanted)")
    if folder.lastPathComponent != wanted { failed = true }
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: false)
}
try check("game", "GAME")
try check("Game", "GAME2")
try check("A long name (1994)", "ALONGNAM")
try check("a long name 2", "ALONGNA2")
try check("Café", "CAFE")
try check("con", "PROGRAM")
try check("com1", "PROGRAM2")
try check("日本", "PROGRAM3")
try check("../..", "PROGRAM4")
for _ in 3...9 { try FileManager.default.createDirectory(at: drives.free(for: "longname"), withIntermediateDirectories: false) }
for _ in 0..<3 { try FileManager.default.createDirectory(at: drives.free(for: "longname"), withIntermediateDirectories: false) }
try check("longname", "LONGNA11")
exit(failed ? 1 : 0)
