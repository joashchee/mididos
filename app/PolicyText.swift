// The privacy policy as the app shows it, from app/PRIVACY.txt: "# " begins a heading, "- " an item, ** is around what is bold.
import SwiftUI

struct PolicyText: View {
    let text: String
    var body: some View {
        let lines = text.components(separatedBy: "\n").filter { !$0.isEmpty }
        VStack(alignment: .leading, spacing: 10) {
            ForEach(lines.indices, id: \.self) { i in
                let l = lines[i]
                if l.hasPrefix("# ") { Text(l.dropFirst(2)).font(.headline).padding(.top, 14).accessibilityAddTraits(.isHeader) }
                else if l.hasPrefix("- ") { HStack(alignment: .firstTextBaseline, spacing: 8) { Text("\u{2022}").accessibilityHidden(true); marked(String(l.dropFirst(2))) } }
                else { marked(l) }
            }
        }
        .frame(maxWidth: 640, alignment: .leading).frame(maxWidth: .infinity)
    }
    private func marked(_ s: String) -> some View { Text((try? AttributedString(markdown: s)) ?? AttributedString(s)).fixedSize(horizontal: false, vertical: true) }
}
