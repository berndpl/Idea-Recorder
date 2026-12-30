import CoreGraphics
import CoreText
import Foundation
import ImageIO
import UniformTypeIdentifiers

/// Renders every Visual Lab variant into a contact sheet; with `--generate`
/// the terms come from the on-device model for a sample transcript.
@main struct VisualLabSmoke {
    static let transcript = """
        Okay, quick thought on the recorder. The sleep screen should show what the note was about at a glance. \
        Right now it is a mind map with tiny labels, nobody can read that on e-paper. Better: one strong word, \
        the core topic, and a few clusters around it, so you see where the attention went. The title goes at \
        the bottom, in a pill like the status indicator. Battery matters too, every refresh costs power, so \
        the picture is made once after transcription. And typography: the pixel font is crisp, but a condensed \
        face would fit longer German words. Maybe try halftone or contour lines instead of dots.
        """

    static let sample = VisualSemantics(
        core: "Next",
        topics: [
            .init(term: "Hardware", weight: 3, points: [.init(term: "Display", weight: 3), .init(term: "Battery", weight: 2),
                                                        .init(term: "Buttons", weight: 1)]),
            .init(term: "Model", weight: 2, points: [.init(term: "Prompt", weight: 2), .init(term: "Insights", weight: 2)]),
            .init(term: "Os", weight: 2, points: [.init(term: "Sleep", weight: 2), .init(term: "Sync", weight: 1)]),
            .init(term: "Design", weight: 1, points: [.init(term: "Clusters", weight: 1), .init(term: "Type", weight: 1)]),
        ],
        source: "sample-note",
        madeBy: "Sample")

    static func main() async throws {
        let output = URL(fileURLWithPath: CommandLine.arguments.dropFirst().first { !$0.hasPrefix("--") }
                         ?? "visual-lab.png")
        var semantics = sample
        if CommandLine.arguments.contains("--generate") {
            precondition(VisualSemanticsGenerator.isAvailable, "On-device model unavailable")
            semantics = try await VisualSemanticsGenerator.make(for: transcript, source: "sample-note")
            print("generated core=\(semantics.core)")
            for topic in semantics.topics {
                print("  \(topic.term)·\(topic.weight): " + topic.points.map { "\($0.term)·\($0.weight)" }.joined(separator: " "))
            }
        }
        if CommandLine.arguments.contains("--insights") {
            semantics = VisualSemantics.fromInsights(NoteInsights(
                title: "Sleep screen", takeaways: [
                    "The sleep screen should show the note's core topic at a glance.",
                    "Clusters reveal where the attention of the recording went.",
                    "Condensed typography fits longer German words on e-paper."],
                topic: "Recorder design", mindMapPrompt: "", mindMapCenter: "Glance",
                mindMapBranches: ["Screen", "Typography", "Battery life", "Patterns"],
                source: "sample-insights", madeBy: "Sample"))
            print("from insights core=\(semantics.core) topics=\(semantics.topics.map(\.term)) points=\(semantics.topics.flatMap { $0.points.map(\.term) })")
        }
        // Single words only, within the longest limit any variant uses.
        for term in [semantics.core] + semantics.topics.flatMap({ [$0.term] + $0.points.map(\.term) }) {
            precondition(!term.contains(where: \.isWhitespace), "Not a single word: \(term)")
        }

        let title = "Next steps"
        var rasters = [[UInt8]]()
        // Favorites with every text option, new directions, then a round of exploration.
        let favorites = (Array(VisualVariant.newDirections.prefix(2)) + VisualVariant.favorites).flatMap { favorite in
            VisualRubric.TextAmount.allCases.map { favorite.with($0) }
        }
        let explored = VisualVariant.variations(of: VisualVariant.favorites[2].rubric, count: 6, round: 1)
            + [1, 2].map { VisualVariant(id: "surprise-\($0)", name: "Surprise \($0)", direction: "",
                                         rubric: VisualVariant.surprise(round: $0)) }
        let variants = favorites + VisualVariant.newDirections.dropFirst(2) + explored
        let mustDiffer = favorites.count + VisualVariant.newDirections.count - 2
        let columns = 4, cell = 200, gap = 12
        let sheetWidth = columns * cell + (columns + 1) * gap
        let rows = (variants.count + columns - 1) / columns
        let sheetHeight = rows * (cell + 26) + (rows + 1) * gap
        guard let sheet = CGContext(data: nil, width: sheetWidth, height: sheetHeight, bitsPerComponent: 8,
                                    bytesPerRow: sheetWidth, space: CGColorSpaceCreateDeviceGray(),
                                    bitmapInfo: CGImageAlphaInfo.none.rawValue) else { fatalError() }
        sheet.setFillColor(gray: 0.85, alpha: 1)
        sheet.fill(CGRect(x: 0, y: 0, width: sheetWidth, height: sheetHeight))
        for (index, variant) in variants.enumerated() {
            guard let image = VisualLabRenderer.render(semantics, title: title, rubric: variant.rubric),
                  image.width == 200, image.height == 200, let data = image.dataProvider?.data as Data? else {
                preconditionFailure("Could not render \(variant.name)")
            }
            precondition(data.allSatisfy { $0 == 0 || $0 == 255 }, "\(variant.name) is not 1-bit")
            precondition(data.contains(0), "\(variant.name) is blank")
            let raster = Array(data)
            precondition(index >= mustDiffer || !rasters.contains(raster), "\(variant.name) repeats another variant")
            rasters.append(raster)
            let column = index % columns, row = index / columns
            let x = gap + column * (cell + gap)
            let top = gap + row * (cell + 26 + gap)
            sheet.draw(image, in: CGRect(x: x, y: sheetHeight - top - cell, width: cell, height: cell))
            let font = CTFontCreateWithName("Helvetica-Bold" as CFString, 13, nil)
            let label = NSAttributedString(string: "\(variant.name) · \(variant.direction)", attributes: [
                NSAttributedString.Key(kCTFontAttributeName as String): font,
                NSAttributedString.Key(kCTForegroundColorFromContextAttributeName as String): true,
            ])
            sheet.setFillColor(gray: 0, alpha: 1)
            sheet.textPosition = CGPoint(x: x, y: sheetHeight - top - cell - 18)
            CTLineDraw(CTLineCreateWithAttributedString(label), sheet)
        }
        guard let image = sheet.makeImage(),
              let destination = CGImageDestinationCreateWithURL(output as CFURL, UTType.png.identifier as CFString, 1, nil)
        else { fatalError() }
        CGImageDestinationAddImage(destination, image, nil)
        precondition(CGImageDestinationFinalize(destination))
        print("rendered \(rasters.count) distinct variants → \(output.path)")

        // Feedback: the payload names likes and dislikes and carries rubrics that decode back.
        let liked = VisualVariant.favorites[0], disliked = VisualVariant.favorites[1]
        let payload = VisualFeedback.payload([
            VisualFeedback(name: liked.name, direction: liked.direction, rubric: liked.rubric, verdict: .like,
                           noteNumber: 20, noteTitle: "Next steps"),
            VisualFeedback(name: "Say \"hi\"", direction: "", rubric: disliked.rubric, verdict: .dislike),
        ])
        precondition(payload.hasPrefix("Visual Lab feedback — 1 liked, 1 disliked"), payload)
        precondition(payload.contains("\nLiked\n- Topography (Contour lines): ") && payload.contains("— on #20 “Next steps”"), payload)
        precondition(payload.contains("\nDisliked\n- Say \"hi\": "), payload)
        struct Row: Decodable { let verdict: String; let name: String; let rubric: VisualRubric }
        let json = payload.components(separatedBy: "```json\n")[1].components(separatedBy: "\n```")[0]
        let decoded = try! JSONDecoder().decode([Row].self, from: Data(json.utf8))
        precondition(decoded.map(\.verdict) == ["like", "dislike"] && decoded[0].rubric == liked.rubric && decoded[1].name == "Say \"hi\"")
        precondition(liked.rubric.key == liked.rubric.key && liked.rubric.key != disliked.rubric.key)
        print("feedback payload ok")
    }
}
