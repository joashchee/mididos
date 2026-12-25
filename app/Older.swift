// What iOS 15 does another way. It is the oldest system the app runs on: every iPhone and iPad that stops at 13 or 14 can have it.
import SwiftUI
import UIKit

struct Pages<Content: View>: View {
    @ViewBuilder let content: () -> Content
    var body: some View {
        if #available(iOS 16, *) { NavigationStack(root: content) } else { NavigationView(content: content).navigationViewStyle(.stack) }
    }
}
extension View {
    /// The system's bars and edge swipes stay out of the picture's way.
    @ViewBuilder func undisturbed() -> some View {
        if #available(iOS 16, *) { persistentSystemOverlays(.hidden).defersSystemGestures(on: .vertical) } else { self }
    }
}
struct ShareButton: View {
    let title: String, file: URL
    @State private var open = false
    var body: some View { Button(title) { open = true }.sheet(isPresented: $open) { Sheet(file: file) } }
    private struct Sheet: UIViewControllerRepresentable {
        let file: URL
        func makeUIViewController(context: Context) -> UIActivityViewController { UIActivityViewController(activityItems: [file], applicationActivities: nil) }
        func updateUIViewController(_ v: UIActivityViewController, context: Context) {}
    }
}
