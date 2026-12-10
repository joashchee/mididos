// swift-tools-version:5.9
// The start of the Apple host (macOS, iPadOS, iOS): what it shares between them. No app yet.
import PackageDescription

let package = Package(
    name: "MididosKit",
    platforms: [.macOS(.v13), .iOS(.v16)],
    products: [.library(name: "MididosKit", targets: ["MididosKit"])],
    targets: [.target(name: "MididosKit")]
)
