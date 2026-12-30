import CoreGraphics
import CoreText
import Foundation
import ImageIO
import UniformTypeIdentifiers

/// Renders a note-specific visual mark at the Recorder's native 200 × 200 pixels.
enum MindMapImage {
    static let size = 200
    private static let ringRadius: CGFloat = 64
    private static let centerDot: CGFloat = 7
    private static let branchDot: CGFloat = 3.5
    private static let maxLabelCharacters = 14

    enum Style: String, CaseIterable, Identifiable {
        case signature, hub, orbit, wordField, index

        var id: String { rawValue }

        var title: String {
            switch self {
            case .signature: "Ink signature"
            case .hub: "Classic map"
            case .orbit: "Orbit"
            case .wordField: "Word field"
            case .index: "Idea index"
            }
        }

        var description: String {
            switch self {
            case .signature: "One note-specific, text-free ink gesture."
            case .hub: "A central thought with its associations."
            case .orbit: "Ideas held in a calm circular field."
            case .wordField: "Meaning through word size and spacing alone."
            case .index: "Key phrases in a compact, readable list."
            }
        }
    }

    static func render(style: Style, center: String, branches: [String], mark: NoteVisualMark?) -> CGImage? {
        switch style {
        case .signature:
            guard let mark else { return nil }
            return render(mark: mark)
        case .hub:
            return render(center: center, branches: branches)
        case .orbit:
            return renderOrbit(center: center, branches: branches)
        case .wordField:
            return renderWordField(center: center, branches: branches)
        case .index:
            return renderIndex(center: center, branches: branches)
        }
    }

    static func render(center: String, branches: [String]) -> CGImage? {
        let side = CGFloat(size)
        guard let context = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8,
                                      bytesPerRow: size, space: CGColorSpaceCreateDeviceGray(),
                                      bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        // Hard pixel edges, like the e-paper.
        context.setShouldAntialias(false)
        context.setAllowsFontSmoothing(false)
        context.setFillColor(gray: 1, alpha: 1)
        context.fill(CGRect(x: 0, y: 0, width: side, height: side))
        context.setFillColor(gray: 0, alpha: 1)
        context.setStrokeColor(gray: 0, alpha: 1)
        context.setLineWidth(1)

        // Core Graphics counts y upwards; positions below are in screen terms (y down).
        func flip(_ point: CGPoint) -> CGPoint { CGPoint(x: point.x, y: side - point.y) }
        let middle = CGPoint(x: side / 2, y: side / 2)
        let ideas = Array(branches.prefix(6))
        let points = ideas.indices.map { index -> CGPoint in
            let angle = -CGFloat.pi / 2 + CGFloat(index) * 2 * .pi / CGFloat(max(ideas.count, 1))
            return CGPoint(x: middle.x + cos(angle) * ringRadius, y: middle.y + sin(angle) * ringRadius)
        }

        for point in points {
            context.move(to: flip(middle))
            context.addLine(to: flip(point))
        }
        context.strokePath()
        dot(context, at: flip(middle), radius: centerDot)
        for point in points { dot(context, at: flip(point), radius: branchDot) }

        let bold = CTFontCreateWithName("Helvetica-Bold" as CFString, 12, nil)
        let regular = CTFontCreateWithName("Helvetica-Bold" as CFString, 10, nil)
        label(context, short(center), font: bold, centeredAt: CGPoint(x: middle.x, y: middle.y + centerDot + 10),
              side: side)
        for (point, idea) in zip(points, ideas) {
            // Labels sit outside their dot: above for the top half, below otherwise.
            let offset: CGFloat = point.y < middle.y - 1 ? -(branchDot + 7) : branchDot + 9
            label(context, short(idea), font: regular, centeredAt: CGPoint(x: point.x, y: point.y + offset), side: side)
        }
        // Anything not fully drawn becomes white, as on the 1-bit panel.
        if let pixels = context.data?.assumingMemoryBound(to: UInt8.self) {
            for index in 0..<(size * size) { pixels[index] = pixels[index] < 128 ? 0 : 255 }
        }
        return context.makeImage()
    }

    static func render(mark: NoteVisualMark) -> CGImage? {
        guard mark.isValid,
              let context = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8,
                                      bytesPerRow: size, space: CGColorSpaceCreateDeviceGray(),
                                      bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        context.setShouldAntialias(false)
        context.setAllowsFontSmoothing(false)
        context.setFillColor(gray: 1, alpha: 1)
        context.fill(CGRect(x: 0, y: 0, width: size, height: size))
        context.setStrokeColor(gray: 0, alpha: 1)
        context.setFillColor(gray: 0, alpha: 1)
        context.setLineCap(.round)
        context.setLineJoin(.round)

        for stroke in mark.strokes {
            context.setLineWidth(CGFloat(stroke.width))
            context.beginPath()
            for (index, point) in stroke.path.enumerated() {
                let position = CGPoint(x: point.x, y: size - point.y)
                if index == 0 { context.move(to: position) }
                else { context.addLine(to: position) }
            }
            context.strokePath()
        }
        for dot in mark.dots {
            let center = CGPoint(x: dot.x, y: size - dot.y)
            let radius = CGFloat(dot.radius)
            context.fillEllipse(in: CGRect(x: center.x - radius, y: center.y - radius,
                                           width: 2 * radius, height: 2 * radius))
        }
        if let pixels = context.data?.assumingMemoryBound(to: UInt8.self) {
            for index in 0..<(size * size) { pixels[index] = pixels[index] < 128 ? 0 : 255 }
        }
        return context.makeImage()
    }

    static func dragProvider(for image: CGImage, noteNumber: Int, style: Style) -> NSItemProvider {
        dragProvider(for: image, noteNumber: noteNumber,
                     name: style == .signature ? "mind-map-note-\(noteNumber)" : "note-\(style.rawValue)-\(noteNumber)")
    }

    static func dragProvider(for image: CGImage, noteNumber: Int, name: String) -> NSItemProvider {
        let provider = NSItemProvider()
        provider.suggestedName = name
        provider.registerDataRepresentation(forTypeIdentifier: UTType.png.identifier, visibility: .all) { completion in
            let progress = Progress(totalUnitCount: 1)
            let data = NSMutableData()
            guard let destination = CGImageDestinationCreateWithData(data, UTType.png.identifier as CFString, 1, nil) else {
                completion(nil, CocoaError(.fileWriteUnknown))
                progress.completedUnitCount = 1
                return progress
            }
            CGImageDestinationAddImage(destination, image, nil)
            guard CGImageDestinationFinalize(destination) else {
                completion(nil, CocoaError(.fileWriteUnknown))
                progress.completedUnitCount = 1
                return progress
            }
            completion(data as Data, nil)
            progress.completedUnitCount = 1
            return progress
        }
        return provider
    }

    private static func renderOrbit(center: String, branches: [String]) -> CGImage? {
        guard let context = makeCanvas() else { return nil }
        let middle = CGPoint(x: 100, y: 100)
        context.setLineWidth(1)
        context.strokeEllipse(in: CGRect(x: 43, y: 43, width: 114, height: 114))
        context.setLineWidth(2)
        context.strokeEllipse(in: CGRect(x: 94, y: 94, width: 12, height: 12))
        label(context, short(center), font: font(size: 12, bold: true), centeredAt: CGPoint(x: 100, y: 101),
              side: CGFloat(size))
        let ideas = Array(branches.prefix(6))
        for (index, idea) in ideas.enumerated() {
            let angle = -CGFloat.pi / 2 + CGFloat(index) * 2 * .pi / CGFloat(max(ideas.count, 1))
            let point = CGPoint(x: middle.x + cos(angle) * 72, y: middle.y + sin(angle) * 72)
            label(context, short(idea), font: font(size: 9, bold: false), centeredAt: point, side: CGFloat(size))
        }
        return finish(context)
    }

    private static func renderWordField(center: String, branches: [String]) -> CGImage? {
        guard let context = makeCanvas() else { return nil }
        let middle = CGPoint(x: 100, y: 100)
        let ideas = Array(branches.prefix(6))
        let points = ideas.indices.map { index -> CGPoint in
            let angle = -CGFloat.pi / 2 + CGFloat(index) * 2 * .pi / CGFloat(max(ideas.count, 1))
            return CGPoint(x: middle.x + cos(angle) * 69, y: middle.y + sin(angle) * 69)
        }
        for (point, idea) in zip(points, ideas) {
            label(context, short(idea), font: font(size: 10, bold: false), centeredAt: point, side: CGFloat(size))
        }
        label(context, short(center), font: font(size: 15, bold: true), centeredAt: middle, side: CGFloat(size))
        return finish(context)
    }

    private static func renderIndex(center: String, branches: [String]) -> CGImage? {
        guard let context = makeCanvas() else { return nil }
        label(context, short(center), font: font(size: 14, bold: true), centeredAt: CGPoint(x: 100, y: 31),
              side: CGFloat(size))
        context.setLineWidth(1)
        context.move(to: CGPoint(x: 20, y: CGFloat(size - 52)))
        context.addLine(to: CGPoint(x: 180, y: CGFloat(size - 52)))
        context.strokePath()
        for (index, idea) in branches.prefix(6).enumerated() {
            let column = index % 2, row = index / 2
            let x = CGFloat(column == 0 ? 20 : 108)
            let screenY = CGFloat(76 + row * 37)
            let contextY = CGFloat(size) - screenY
            context.fillEllipse(in: CGRect(x: x, y: contextY - 2, width: 4, height: 4))
            label(context, short(idea), font: font(size: 10, bold: false),
                  centeredAt: CGPoint(x: x + 44, y: screenY + 1), side: CGFloat(size))
        }
        return finish(context)
    }

    private static func makeCanvas() -> CGContext? {
        guard let context = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8,
                                      bytesPerRow: size, space: CGColorSpaceCreateDeviceGray(),
                                      bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        context.setShouldAntialias(false)
        context.setAllowsFontSmoothing(false)
        context.setFillColor(gray: 1, alpha: 1)
        context.fill(CGRect(x: 0, y: 0, width: size, height: size))
        context.setFillColor(gray: 0, alpha: 1)
        context.setStrokeColor(gray: 0, alpha: 1)
        return context
    }

    private static func font(size: CGFloat, bold: Bool) -> CTFont {
        CTFontCreateWithName((bold ? "Helvetica-Bold" : "Helvetica") as CFString, size, nil)
    }

    private static func finish(_ context: CGContext) -> CGImage? {
        if let pixels = context.data?.assumingMemoryBound(to: UInt8.self) {
            for index in 0..<(size * size) { pixels[index] = pixels[index] < 128 ? 0 : 255 }
        }
        return context.makeImage()
    }

    private static func short(_ text: String) -> String {
        text.count <= maxLabelCharacters ? text : String(text.prefix(maxLabelCharacters - 1)) + "…"
    }

    private static func dot(_ context: CGContext, at point: CGPoint, radius: CGFloat) {
        context.fillEllipse(in: CGRect(x: point.x - radius, y: point.y - radius, width: radius * 2, height: radius * 2))
    }

    /// Centred on `point` (screen terms), nudged to stay inside the frame.
    private static func label(_ context: CGContext, _ text: String, font: CTFont, centeredAt point: CGPoint,
                              side: CGFloat) {
        let attributes: [NSAttributedString.Key: Any] = [
            NSAttributedString.Key(kCTFontAttributeName as String): font,
            NSAttributedString.Key(kCTForegroundColorFromContextAttributeName as String): true,
        ]
        let line = CTLineCreateWithAttributedString(NSAttributedString(string: text, attributes: attributes))
        let width = CGFloat(CTLineGetTypographicBounds(line, nil, nil, nil))
        let x = min(max(2, (point.x - width / 2).rounded()), side - width - 2)
        let baseline = min(max(10, (point.y + 4).rounded()), side - 3)
        // A white backing keeps the label readable where lines pass behind it.
        context.saveGState()
        context.setFillColor(gray: 1, alpha: 1)
        context.fill(CGRect(x: x - 2, y: side - baseline - 3, width: width + 4, height: 13))
        context.restoreGState()
        context.textPosition = CGPoint(x: x, y: side - baseline)
        CTLineDraw(line, context)
    }
}
