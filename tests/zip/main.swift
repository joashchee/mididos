// SPDX-License-Identifier: GPL-2.0-or-later
// unzip-test ZIP FOLDER: unpacks, or prints why not and ends with 1.
import Foundation

do {
    try Zip.unpack(URL(fileURLWithPath: CommandLine.arguments[1]), into: URL(fileURLWithPath: CommandLine.arguments[2]))
} catch {
    print(error.localizedDescription)
    exit(1)
}
