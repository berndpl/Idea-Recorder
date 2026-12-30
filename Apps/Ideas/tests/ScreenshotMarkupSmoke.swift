import CoreGraphics
import Foundation

/// Checks screenshot markup: pixel-grid strokes, a saved markup reads back
/// the same, and the exported copy lays the pink over the screenshot.
/// xcrun swiftc -parse-as-library tests/ScreenshotMarkupSmoke.swift Ideas/ScreenshotMarkup.swift \
///   Ideas/Platform.swift -o /tmp/ScreenshotMarkupSmoke && /tmp/ScreenshotMarkupSmoke
@main struct ScreenshotMarkupSmoke {
    @MainActor static func main() throws {
        var markup = PixelMarkup(width: 200, height: 200)
        assert(markup.isEmpty)

        // A horizontal line: each point is a 2 x 2 dab reaching right and down,
        // so a 10-pixel run covers 11 x 2 whole pixels and nothing beside it.
        markup.line(from: (10, 20), to: (19, 20))
        var drawn = 0
        for y in 0..<200 { for x in 0..<200 where markup.isSet(x, y) { drawn += 1 } }
        check(drawn == 11 * 2, "line is \(drawn) px, expected 22")
        check(markup.isSet(10, 20) && markup.isSet(20, 21), "line covers its run")
        check(!markup.isSet(9, 20) && !markup.isSet(21, 20) && !markup.isSet(15, 19) && !markup.isSet(15, 22),
              "nothing outside the run")

        // A diagonal steps pixel by pixel; the edges clip instead of crashing.
        markup.line(from: (195, 195), to: (205, 205))
        check(markup.isSet(199, 199), "diagonal reaches the corner")

        // ⇧ locks a line to the nearer axis through its start.
        check(PixelMarkup.axisLocked(from: (50, 50), to: (90, 57)) == (90, 50), "mostly across: horizontal")
        check(PixelMarkup.axisLocked(from: (50, 50), to: (44, 10)) == (50, 10), "mostly up: vertical")

        // Saved and read back identically.
        let folder = FileManager.default.temporaryDirectory.appending(component: "markup-smoke-\(getpid())")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: folder) }
        let file = folder.appending(component: "marks.png")
        try PixelMarkup.writePNG(markup.image()!, to: file)
        check(PixelMarkup(contentsOf: file, width: 200, height: 200) == markup, "round trip")
        check(PixelMarkup(contentsOf: file, width: 100, height: 100) == nil, "other size is rejected")

        // Export: pink over a white screenshot, untouched pixels stay white.
        let white = CGContext(data: nil, width: 200, height: 200, bitsPerComponent: 8, bytesPerRow: 0,
                              space: CGColorSpaceCreateDeviceRGB(),
                              bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        white.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
        white.fill(CGRect(x: 0, y: 0, width: 200, height: 200))
        let composite = markup.composite(over: white.makeImage()!)!
        check(rgb(composite, 12, 20) == (255, 45, 120), "drawn pixel is pink, got \(rgb(composite, 12, 20))")
        check(rgb(composite, 100, 100) == (255, 255, 255), "untouched pixel stays white")

        // The gallery: the plain screenshot, then the marked-up one, then plain again after Clear.
        let shot = folder.appending(component: "shot.png")
        try PixelMarkup.writePNG(white.makeImage()!, to: shot)
        check(rgb(ScreenshotMarkupModel.picture(of: shot)!, 12, 20) == (255, 255, 255), "no markup: the screenshot itself")
        check(ScreenshotMarkupModel.exportedCopy(of: shot) == nil, "no markup: the original is dragged out")
        let model = ScreenshotMarkupModel()
        model.load(shot)
        model.beginStroke()
        model.markup!.line(from: (10, 20), to: (19, 20))
        model.endStroke()
        check(rgb(ScreenshotMarkupModel.picture(of: shot)!, 12, 20) == (255, 45, 120), "the gallery shows the markup")
        check(rgb(ScreenshotMarkupModel.picture(of: shot)!, 100, 100) == (255, 255, 255), "and the screenshot below it")
        let copy = ScreenshotMarkupModel.exportedCopy(of: shot)
        check(copy.flatMap(Platform.pixels).map { rgb($0, 12, 20) == (255, 45, 120) } == true, "the marked-up copy is dragged out")
        check(rgb(Platform.pixels(contentsOf: shot)!, 12, 20) == (255, 255, 255), "the original stays as it was")
        model.clear()
        check(rgb(ScreenshotMarkupModel.picture(of: shot)!, 12, 20) == (255, 255, 255), "cleared: plain again")
        print("ScreenshotMarkupSmoke PASS")
    }

    static func check(_ condition: Bool, _ message: String) {
        if !condition { print("FAIL: \(message)"); exit(1) }
    }

    /// Top-left origin, like the screenshot.
    static func rgb(_ image: CGImage, _ x: Int, _ y: Int) -> (UInt8, UInt8, UInt8) {
        let context = CGContext(data: nil, width: image.width, height: image.height, bitsPerComponent: 8,
                                bytesPerRow: image.width * 4, space: CGColorSpaceCreateDeviceRGB(),
                                bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
        let bytes = context.data!.bindMemory(to: UInt8.self, capacity: image.width * image.height * 4)
        let index = (y * image.width + x) * 4
        return (bytes[index], bytes[index + 1], bytes[index + 2])
    }
}
