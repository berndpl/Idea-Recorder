import CoreGraphics
import Foundation
import ImageIO
import SwiftUI
import UniformTypeIdentifiers
#if os(macOS)
import AppKit
#endif

/// Pink pixels drawn over a Recorder screenshot, on the screenshot's own
/// pixel grid, so a mark is as crisp and coarse as the e‑paper it points at.
struct PixelMarkup: Equatable {
    let width: Int
    let height: Int
    private(set) var pixels: [Bool]

    /// Strokes are two screen pixels wide, like the Recorder's own lines.
    static let brush = 2
    static let color = (red: UInt8(255), green: UInt8(45), blue: UInt8(120))

    init(width: Int, height: Int) {
        self.width = width
        self.height = height
        pixels = Array(repeating: false, count: width * height)
    }

    var isEmpty: Bool { !pixels.contains(true) }

    func isSet(_ x: Int, _ y: Int) -> Bool {
        (0..<width).contains(x) && (0..<height).contains(y) && pixels[y * width + x]
    }

    mutating func dab(_ x: Int, _ y: Int) {
        for dy in 0..<Self.brush {
            for dx in 0..<Self.brush {
                let px = x + dx - Self.brush / 2 + 1, py = y + dy - Self.brush / 2 + 1
                if (0..<width).contains(px), (0..<height).contains(py) { pixels[py * width + px] = true }
            }
        }
    }

    /// Bresenham, so diagonal strokes step like pixel art instead of blurring.
    /// `end` moved onto the horizontal or vertical through `start`, whichever is nearer.
    static func axisLocked(from start: (x: Int, y: Int), to end: (x: Int, y: Int)) -> (x: Int, y: Int) {
        abs(end.x - start.x) >= abs(end.y - start.y) ? (end.x, start.y) : (start.x, end.y)
    }

    mutating func line(from start: (x: Int, y: Int), to end: (x: Int, y: Int)) {
        var x = start.x, y = start.y
        let dx = abs(end.x - x), dy = -abs(end.y - y)
        let sx = x < end.x ? 1 : -1, sy = y < end.y ? 1 : -1
        var error = dx + dy
        while true {
            dab(x, y)
            if x == end.x && y == end.y { break }
            let doubled = 2 * error
            if doubled >= dy { error += dy; x += sx }
            if doubled <= dx { error += dx; y += sy }
        }
    }

    /// Pink where drawn, transparent elsewhere.
    func image() -> CGImage? {
        var bytes = [UInt8](repeating: 0, count: width * height * 4)
        for (index, set) in pixels.enumerated() where set {
            bytes[index * 4] = Self.color.red
            bytes[index * 4 + 1] = Self.color.green
            bytes[index * 4 + 2] = Self.color.blue
            bytes[index * 4 + 3] = 255
        }
        guard let provider = CGDataProvider(data: Data(bytes) as CFData) else { return nil }
        return CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4,
                       space: CGColorSpaceCreateDeviceRGB(),
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue),
                       provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
    }

    /// The screenshot with the markup on top, at the screenshot's resolution.
    func composite(over base: CGImage) -> CGImage? {
        guard let marks = image(),
              let context = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0,
                                      space: CGColorSpaceCreateDeviceRGB(),
                                      bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)
        else { return nil }
        context.interpolationQuality = .none
        let rect = CGRect(x: 0, y: 0, width: width, height: height)
        context.draw(base, in: rect)
        context.draw(marks, in: rect)
        return context.makeImage()
    }

    /// Reads a saved markup: every opaque pixel is drawn.
    init?(contentsOf url: URL, width: Int, height: Int) {
        guard let source = CGImageSourceCreateWithURL(url as CFURL, nil),
              let image = CGImageSourceCreateImageAtIndex(source, 0, nil),
              image.width == width, image.height == height,
              let context = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8,
                                      bytesPerRow: width * 4, space: CGColorSpaceCreateDeviceRGB(),
                                      bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue),
              let data = context.data
        else { return nil }
        context.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
        let bytes = data.bindMemory(to: UInt8.self, capacity: width * height * 4)
        self.init(width: width, height: height)
        for index in 0..<(width * height) where bytes[index * 4 + 3] > 127 { pixels[index] = true }
    }

    static func writePNG(_ image: CGImage, to url: URL) throws {
        guard let destination = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)
        else { throw CocoaError(.fileWriteUnknown) }
        CGImageDestinationAddImage(destination, image, nil)
        guard CGImageDestinationFinalize(destination) else { throw CocoaError(.fileWriteUnknown) }
    }
}

/// The markup of the screenshot being viewed: drawing, undo and its file in
/// Screenshots/Markup/ (kept apart, so it never counts as a screenshot).
@MainActor @Observable
final class ScreenshotMarkupModel {
    private(set) var file: URL?
    private(set) var base: CGImage?
    var markup: PixelMarkup?
    private var undoStack: [PixelMarkup] = []
    var canUndo: Bool { !undoStack.isEmpty }
    var hasMarks: Bool { markup.map { !$0.isEmpty } ?? false }

    static func markupFile(for screenshot: URL) -> URL {
        screenshot.deletingLastPathComponent()
            .appending(component: "Markup", directoryHint: .isDirectory)
            .appending(component: screenshot.lastPathComponent)
    }

    func load(_ screenshot: URL) {
        guard screenshot != file else { return }
        file = screenshot
        undoStack = []
        base = Platform.pixels(contentsOf: screenshot)
        guard let base else { markup = nil; return }
        markup = PixelMarkup(contentsOf: Self.markupFile(for: screenshot), width: base.width, height: base.height)
            ?? PixelMarkup(width: base.width, height: base.height)
    }

    func beginStroke() {
        if let markup { undoStack.append(markup) }
    }

    func endStroke() { save() }

    func undo() {
        guard let previous = undoStack.popLast() else { return }
        markup = previous
        save()
    }

    func clear() {
        guard let base, hasMarks else { return }
        beginStroke()
        markup = PixelMarkup(width: base.width, height: base.height)
        save()
    }

    /// The screenshot as last saved, with its markup on top if it has any.
    /// Screenshots without markup cost only a look for the file, so a large gallery stays quick.
    static func picture(of screenshot: URL) -> CGImage? {
        guard let base = Platform.pixels(contentsOf: screenshot) else { return nil }
        return marks(on: screenshot, base: base)?.composite(over: base) ?? base
    }

    private static func marks(on screenshot: URL, base: CGImage) -> PixelMarkup? {
        let saved = markupFile(for: screenshot)
        guard FileManager.default.fileExists(atPath: saved.path) else { return nil }
        return PixelMarkup(contentsOf: saved, width: base.width, height: base.height)
    }

    /// The marked-up screenshot for dragging out, else nil (drag the original).
    static func exportedCopy(of file: URL) -> URL? {
        guard let base = Platform.pixels(contentsOf: file), let marks = marks(on: file, base: base), !marks.isEmpty,
              let image = marks.composite(over: base) else { return nil }
        let folder = FileManager.default.temporaryDirectory.appending(component: "Ideas Markup", directoryHint: .isDirectory)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let url = folder.appending(component: file.lastPathComponent)
        return (try? PixelMarkup.writePNG(image, to: url)) != nil ? url : nil
    }

    private func save() {
        guard let file, let markup else { return }
        let url = Self.markupFile(for: file)
        if markup.isEmpty {
            try? FileManager.default.removeItem(at: url)
            return
        }
        try? FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        if let image = markup.image() { try? PixelMarkup.writePNG(image, to: url) }
    }
}

/// The screenshot scaled up crisply, its markup on top; with `drawing` on,
/// dragging draws pink on the pixel grid, ⌘-dragging draws a straight line and
/// ⇧-dragging a perfectly horizontal or vertical one.
struct ScreenshotCanvas: View {
    let model: ScreenshotMarkupModel
    let drawing: Bool
    @State private var strokeStart: (x: Int, y: Int)?
    @State private var lastPoint: (x: Int, y: Int)?
    @State private var strokeBase: PixelMarkup?
    @State private var crosshairShown = false

    #if os(macOS)
    private func setCrosshair(_ shown: Bool) {
        guard shown != crosshairShown else { return }
        crosshairShown = shown
        if shown { NSCursor.crosshair.push() } else { NSCursor.pop() }
    }
    #endif

    var body: some View {
        if let base = model.base {
            let pixels = CGSize(width: base.width, height: base.height)
            Image(decorative: base, scale: 1)
                .interpolation(.none)
                .resizable()
                .aspectRatio(pixels, contentMode: .fit)
                .overlay {
                    if let marks = model.markup?.image() {
                        Image(decorative: marks, scale: 1).interpolation(.none).resizable()
                    }
                }
                .overlay {
                    if drawing {
                        GeometryReader { geometry in
                            Color.clear
                                .contentShape(Rectangle())
                                .gesture(stroke(in: geometry.size, pixels: pixels))
                                #if os(macOS)
                                .onHover { inside in setCrosshair(inside) }
                                .onDisappear { setCrosshair(false) }
                                #endif
                        }
                    }
                }
        }
    }

    private func stroke(in size: CGSize, pixels: CGSize) -> some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { value in
                let point = (x: min(Int(pixels.width) - 1, max(0, Int(value.location.x / size.width * pixels.width))),
                             y: min(Int(pixels.height) - 1, max(0, Int(value.location.y / size.height * pixels.height))))
                if strokeStart == nil {
                    model.beginStroke()
                    strokeStart = point
                    lastPoint = point
                    strokeBase = model.markup
                }
                guard var markup = model.markup, let start = strokeStart, let last = lastPoint else { return }
                let modifiers = lineModifiers
                if modifiers.straight || modifiers.axis, let base = strokeBase {
                    // A straight line from where the drag began, redrawn as it moves.
                    markup = base
                    markup.line(from: start, to: modifiers.axis ? PixelMarkup.axisLocked(from: start, to: point) : point)
                } else {
                    markup.line(from: last, to: point)
                }
                model.markup = markup
                lastPoint = point
            }
            .onEnded { _ in
                strokeStart = nil
                lastPoint = nil
                strokeBase = nil
                model.endStroke()
            }
    }

    /// ⌘: a straight line; ⇧: one locked to horizontal or vertical.
    private var lineModifiers: (straight: Bool, axis: Bool) {
        #if os(macOS)
        let flags = NSEvent.modifierFlags
        return (flags.contains(.command), flags.contains(.shift))
        #else
        return (false, false)
        #endif
    }
}

/// A screenshot dragged out of Ideas: Finder and Photos save the PNG under
/// its own name, other apps get the image. A file representation, unlike an
/// NSItemProvider made from the file's contents, lands as a file in Finder.
struct ScreenshotExport: Transferable {
    let file: URL

    /// With drawing on it, the marked-up copy; else the screenshot itself.
    @MainActor init(of screenshot: URL) {
        file = ScreenshotMarkupModel.exportedCopy(of: screenshot) ?? screenshot
    }

    static var transferRepresentation: some TransferRepresentation {
        FileRepresentation(exportedContentType: .png) { SentTransferredFile($0.file) }
            .suggestedFileName { $0.file.lastPathComponent }
    }
}

extension View {
    /// Drags the screenshot out only while `enabled`, so drawing isn't taken for a drag.
    @ViewBuilder func screenshotDrag(enabled: Bool = true, _ export: @escaping () -> ScreenshotExport) -> some View {
        if enabled { draggable(export()) } else { self }
    }
}
