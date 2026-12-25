// Reads a zip that is held in memory: stored and deflated entries, their sizes and checksums believed only once they are right.
import Compression
import Foundation

struct ZipReader {
    struct Entry { let name: String, method: Int, packed: Int, size: Int, crc: UInt32, at: Int }
    struct Bad: LocalizedError { let errorDescription: String?; init(_ s: String) { errorDescription = s } }
    let data: Data
    let entries: [Entry]

    init(_ data: Data, most: Int, bytes: Int) throws {
        let d = Data(data); self.data = d                   // from 0
        func n16(_ i: Int) throws -> Int { guard i >= 0, i + 2 <= d.count else { throw Bad("The file is damaged.") }; return Int(d[i]) | Int(d[i + 1]) << 8 }
        func n32(_ i: Int) throws -> Int { try n16(i) | n16(i + 2) << 16 }
        var end = d.count - 22
        while end >= 0, end > d.count - 22 - 65536, try n32(end) != 0x06054B50 { end -= 1 }
        guard end >= 0, try n32(end) == 0x06054B50 else { throw Bad("This is not a .mDOS file.") }
        let count = try n16(end + 10); var i = try n32(end + 16), all: [Entry] = [], total = 0
        guard count <= most else { throw Bad("It holds too many files.") }
        for _ in 0..<count {
            guard try n32(i) == 0x02014B50 else { throw Bad("The file is damaged.") }
            let nameLength = try n16(i + 28), local = try n32(i + 42)
            guard i + 46 + nameLength <= d.count, let name = String(data: d[(i + 46)..<(i + 46 + nameLength)], encoding: .utf8) else { throw Bad("The file is damaged.") }
            guard try n16(i + 8) & 1 == 0 else { throw Bad("It is encrypted.") }
            guard try n32(local) == 0x04034B50 else { throw Bad("The file is damaged.") }
            let e = Entry(name: name, method: try n16(i + 10), packed: try n32(i + 20), size: try n32(i + 24), crc: UInt32(try n32(i + 16)), at: local + 30 + (try n16(local + 26)) + (try n16(local + 28)))
            guard e.at + e.packed <= d.count else { throw Bad("The file is damaged.") }
            total += e.size; guard total <= bytes else { throw Bad("It is too large.") }
            all.append(e); i += 46 + nameLength + (try n16(i + 30)) + (try n16(i + 32))
        }
        entries = all
    }
    func read(_ e: Entry) throws -> Data {
        let from = data[e.at..<(e.at + e.packed)]; var out: Data
        switch e.method {
        case 0: guard e.packed == e.size else { throw Bad("The file is damaged.") }; out = Data(from)
        case 8:
            out = Data(count: e.size + 1)                   // one more, so that too much is noticed
            let n = out.withUnsafeMutableBytes { o in from.withUnsafeBytes { f in
                compression_decode_buffer(o.bindMemory(to: UInt8.self).baseAddress!, e.size + 1, f.bindMemory(to: UInt8.self).baseAddress ?? UnsafePointer(bitPattern: 1)!, e.packed, nil, COMPRESSION_ZLIB) } }
            guard n == e.size else { throw Bad("\(e.name) is damaged.") }
            out.removeLast()
        default: throw Bad("\(e.name) is packed in a way that is not known here.")
        }
        guard Self.crc(out) == e.crc else { throw Bad("\(e.name) is damaged.") }
        return out
    }
    private static let table: [UInt32] = (0..<256).map { (0..<8).reduce(UInt32($0)) { c, _ in c & 1 == 1 ? c >> 1 ^ 0xEDB88320 : c >> 1 } }
    static func crc(_ d: Data) -> UInt32 { ~d.reduce(~UInt32(0)) { table[Int(UInt8(truncatingIfNeeded: $0) ^ $1)] ^ $0 >> 8 } }
}
