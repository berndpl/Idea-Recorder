import SwiftUI
#if os(macOS)
import AppKit
typealias PlatformFont = NSFont
typealias PlatformColor = NSColor
#else
import UIKit
typealias PlatformFont = UIFont
typealias PlatformColor = UIColor
#endif

/// The block structure of the Recorder's Markdown: headings, paragraphs and
/// (nested) bulleted or numbered list items. Inline styling stays Markdown.
enum MarkdownBlock: Equatable {
    case heading(level: Int, text: String)
    case paragraph(String)
    /// `marker` is "•" or the item's number ("1."); `depth` counts nesting levels.
    case listItem(marker: String, depth: Int, text: String)

    static func parse(_ markdown: String) -> [MarkdownBlock] {
        var blocks: [MarkdownBlock] = []
        var paragraph: [String] = []
        func flush() {
            if !paragraph.isEmpty { blocks.append(.paragraph(paragraph.joined(separator: " "))) }
            paragraph = []
        }
        for raw in markdown.components(separatedBy: .newlines) {
            let indent = raw.prefix { $0 == " " || $0 == "\t" }
                .reduce(0) { $0 + ($1 == "\t" ? 4 : 1) }
            let line = raw.trimmingCharacters(in: .whitespaces)
            if line.isEmpty {
                flush()
                continue
            }
            if let hashes = line.firstIndex(where: { $0 != "#" }), line.hasPrefix("#"),
               line[hashes] == " " {
                flush()
                let level = line.distance(from: line.startIndex, to: hashes)
                blocks.append(.heading(level: min(level, 4), text: String(line[hashes...]).trimmingCharacters(in: .whitespaces)))
                continue
            }
            if let first = line.first, "-*+".contains(first), line.dropFirst().first == " " {
                flush()
                blocks.append(.listItem(marker: "•", depth: indent / 2,
                                        text: String(line.dropFirst(2)).trimmingCharacters(in: .whitespaces)))
                continue
            }
            let digits = line.prefix { $0.isNumber }
            if !digits.isEmpty, digits.count <= 3 {
                let rest = line.dropFirst(digits.count)
                if let delimiter = rest.first, ".)".contains(delimiter), rest.dropFirst().first == " " {
                    flush()
                    blocks.append(.listItem(marker: "\(digits).", depth: indent / 2,
                                            text: String(rest.dropFirst(2)).trimmingCharacters(in: .whitespaces)))
                    continue
                }
            }
            if case .listItem(let marker, let depth, let text)? = blocks.last, paragraph.isEmpty, indent >= 2 {
                // A wrapped continuation of the item above.
                blocks[blocks.count - 1] = .listItem(marker: marker, depth: depth, text: text + " " + line)
                continue
            }
            paragraph.append(line)
        }
        flush()
        return blocks
    }
}

/// Shows the Recorder's Markdown version of a transcript as formatted text:
/// one text view, so a single selection (or Select All) spans the whole note.
#if os(macOS)
struct MarkdownText: NSViewRepresentable {
    let markdown: String

    func makeNSView(context: Context) -> NSTextView {
        // TextKit 1, like MarkdownStyle.size: with TextKit 2 the drawn text ran
        // taller than measured and the last lines were cut off.
        let view = NSTextView(usingTextLayoutManager: false)
        view.isEditable = false
        view.isSelectable = true
        view.drawsBackground = false
        view.isRichText = true
        view.textContainerInset = .zero
        view.textContainer?.lineFragmentPadding = 0
        view.textContainer?.widthTracksTextView = true
        view.textContainer?.containerSize = CGSize(width: 0, height: CGFloat.greatestFiniteMagnitude)
        view.isVerticallyResizable = false
        view.isHorizontallyResizable = false
        view.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        return view
    }

    func updateNSView(_ view: NSTextView, context: Context) {
        let text = MarkdownStyle.attributed(markdown)
        if view.textStorage?.isEqual(to: text) != true {
            view.textStorage?.setAttributedString(text)
            view.invalidateIntrinsicContentSize()
        }
    }

    func sizeThatFits(_ proposal: ProposedViewSize, nsView view: NSTextView, context: Context) -> CGSize? {
        guard let text = view.textStorage else { return nil }
        return MarkdownStyle.size(of: text, width: proposal.width)
    }
}
#else
struct MarkdownText: UIViewRepresentable {
    let markdown: String

    func makeUIView(context: Context) -> UITextView {
        let view = UITextView()
        view.isEditable = false
        view.isSelectable = true
        view.isScrollEnabled = false
        view.backgroundColor = .clear
        view.textContainerInset = .zero
        view.textContainer.lineFragmentPadding = 0
        view.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        return view
    }

    func updateUIView(_ view: UITextView, context: Context) {
        let text = MarkdownStyle.attributed(markdown)
        if !view.attributedText.isEqual(to: text) { view.attributedText = text }
    }

    func sizeThatFits(_ proposal: ProposedViewSize, uiView view: UITextView, context: Context) -> CGSize? {
        MarkdownStyle.size(of: view.attributedText, width: proposal.width)
    }
}
#endif

/// The note as one attributed string, the same on both platforms.
enum MarkdownStyle {
    /// Measures in a separate layout, so SwiftUI's sizing probes (including
    /// a zero width) never change the shown view's own text container.
    static func size(of text: NSAttributedString, width proposed: CGFloat?) -> CGSize {
        guard text.length > 0 else { return CGSize(width: proposed ?? 0, height: 0) }
        let width = max(1, proposed ?? 600)
        let storage = NSTextStorage(attributedString: text)
        let layout = NSLayoutManager()
        let container = NSTextContainer(size: CGSize(width: width, height: .greatestFiniteMagnitude))
        container.lineFragmentPadding = 0
        layout.addTextContainer(container)
        storage.addLayoutManager(layout)
        layout.ensureLayout(for: container)
        return CGSize(width: width, height: ceil(layout.usedRect(for: container).height))
    }

    /// The whole note as one attributed string: headings, paragraphs and
    /// hanging-indented list items, with the transcript's inline emphasis.
    static func attributed(_ markdown: String) -> NSAttributedString {
        let blocks = MarkdownBlock.parse(markdown)
        let body = PlatformFont.preferredFont(forTextStyle: .body)
        let result = NSMutableAttributedString()
        for (index, block) in blocks.enumerated() {
            if index > 0 { result.append(NSAttributedString(string: "\n")) }
            let style = NSMutableParagraphStyle()
            style.lineSpacing = 5
            var isListAfterList = false
            if index > 0, case .listItem = block, case .listItem = blocks[index - 1] { isListAfterList = true }
            style.paragraphSpacingBefore = index == 0 ? 0 : isListAfterList ? 5 : 12
            let paragraph: NSMutableAttributedString
            switch block {
            case .heading(let level, let text):
                let font = level <= 1 ? PlatformFont.preferredFont(forTextStyle: .title2)
                    : level == 2 ? PlatformFont.preferredFont(forTextStyle: .title3)
                    : PlatformFont.preferredFont(forTextStyle: .headline)
                paragraph = inline(text, font: bold(font))
                if index > 0 { style.paragraphSpacingBefore = 18 }
            case .paragraph(let text):
                paragraph = inline(text, font: body)
            case .listItem(let marker, let depth, let text):
                let start = CGFloat(depth) * 20
                let textStart = start + 24
                style.firstLineHeadIndent = start
                style.headIndent = textStart
                style.tabStops = [NSTextTab(textAlignment: .left, location: textStart)]
                paragraph = NSMutableAttributedString(string: marker + "\t", attributes: [
                    .font: PlatformFont.monospacedDigitSystemFont(ofSize: body.pointSize, weight: .regular),
                    .foregroundColor: secondaryLabel,
                ])
                paragraph.append(inline(text, font: body))
            }
            paragraph.addAttribute(.paragraphStyle, value: style, range: NSRange(location: 0, length: paragraph.length))
            result.append(paragraph)
        }
        return result
    }

    private static func inline(_ text: String, font: PlatformFont) -> NSMutableAttributedString {
        let parsed = (try? AttributedString(markdown: text, options: .init(interpretedSyntax: .inlineOnlyPreservingWhitespace)))
            ?? AttributedString(text)
        let result = NSMutableAttributedString()
        for run in parsed.runs {
            var runFont = font
            let intent = run.inlinePresentationIntent ?? []
            if intent.contains(.stronglyEmphasized) { runFont = bold(runFont) }
            if intent.contains(.emphasized) { runFont = italic(runFont) }
            if intent.contains(.code) { runFont = PlatformFont.monospacedSystemFont(ofSize: font.pointSize, weight: .regular) }
            var attributes: [NSAttributedString.Key: Any] = [.font: runFont, .foregroundColor: label]
            if intent.contains(.strikethrough) { attributes[.strikethroughStyle] = NSUnderlineStyle.single.rawValue }
            if let link = run.link { attributes[.link] = link }
            result.append(NSAttributedString(string: String(parsed[run.range].characters), attributes: attributes))
        }
        return result
    }

    #if os(macOS)
    private static var label: PlatformColor { .labelColor }
    private static var secondaryLabel: PlatformColor { .secondaryLabelColor }
    private static func bold(_ font: PlatformFont) -> PlatformFont {
        NSFontManager.shared.convert(font, toHaveTrait: .boldFontMask)
    }
    private static func italic(_ font: PlatformFont) -> PlatformFont {
        NSFontManager.shared.convert(font, toHaveTrait: .italicFontMask)
    }
    #else
    private static var label: PlatformColor { .label }
    private static var secondaryLabel: PlatformColor { .secondaryLabel }
    private static func bold(_ font: PlatformFont) -> PlatformFont { adding(.traitBold, to: font) }
    private static func italic(_ font: PlatformFont) -> PlatformFont { adding(.traitItalic, to: font) }
    private static func adding(_ trait: UIFontDescriptor.SymbolicTraits, to font: PlatformFont) -> PlatformFont {
        guard let descriptor = font.fontDescriptor.withSymbolicTraits(font.fontDescriptor.symbolicTraits.union(trait))
        else { return font }
        return UIFont(descriptor: descriptor, size: font.pointSize)
    }
    #endif
}
