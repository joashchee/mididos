// SPDX-License-Identifier: GPL-2.0-or-later
// archive-test ARCHIVE FOLDER: unpacks onto the C: of the drives in FOLDER and prints the new folder's name, or why not and ends with 1.
// archive-test shipped FOLDER_OF_ARCHIVES FOLDER: puts the programs that come with the app there.
import Foundation

do {
    let a = CommandLine.arguments
    if a[1] == "shipped" {
        try Drives(in: URL(fileURLWithPath: a[3])).make()
        try Archive.putShipped(from: URL(fileURLWithPath: a[2]), onto: Drives(in: URL(fileURLWithPath: a[3])))
    } else {
        print(try Archive.unpack(URL(fileURLWithPath: a[1]), onto: Drives(in: URL(fileURLWithPath: a[2]))).lastPathComponent)
    }
} catch {
    print(error.localizedDescription)
    exit(1)
}
