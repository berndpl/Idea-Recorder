// Measures each Visual Lab typeface at 8–32 px, as rendered at 1 bit: cap and x-height,
// the two stems of "H" (equal = consistent), and the share of edge pixels near the threshold.
// The ramps in VisualRubric.Typeface come from this table: xcrun swiftc TypeRampProbe.swift && ./TypeRampProbe
import CoreGraphics
import CoreText
import Foundation

let fonts = ["Helvetica-Bold", "DINCondensed-Bold", "Georgia-Bold", "ArialRoundedMTBold", "Silom", "Menlo-Bold"]

func render(_ text: String, _ font: CTFont) -> (w: Int, h: Int, gray: [UInt8]) {
    let attr = NSAttributedString(string: text, attributes: [
        NSAttributedString.Key(kCTFontAttributeName as String): font,
        NSAttributedString.Key(kCTForegroundColorFromContextAttributeName as String): true])
    let line = CTLineCreateWithAttributedString(attr)
    var a: CGFloat = 0, d: CGFloat = 0
    let w = Int(ceil(CTLineGetTypographicBounds(line, &a, &d, nil))) + 4, h = Int(ceil(a + d)) + 4
    let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w,
                        space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)!
    ctx.setFillColor(gray: 1, alpha: 1); ctx.fill(CGRect(x: 0, y: 0, width: w, height: h))
    ctx.setFillColor(gray: 0, alpha: 1); ctx.setAllowsFontSmoothing(false)
    ctx.textPosition = CGPoint(x: 2, y: 2 + d); CTLineDraw(line, ctx)
    let p = ctx.data!.assumingMemoryBound(to: UInt8.self)
    return (w, h, Array(UnsafeBufferPointer(start: p, count: w * h)))
}

// Ink rows/columns of a single glyph after 1-bit thresholding.
func inkHeight(_ ch: String, _ font: CTFont) -> Int {
    let r = render(ch, font); var rows = 0
    for y in 0..<r.h where (0..<r.w).contains(where: { r.gray[y * r.w + $0] < 128 }) { rows += 1 }
    return rows
}
// Widths of the black runs crossing "H" at mid height: equal stems render consistently.
func stems(_ font: CTFont) -> [Int] {
    let r = render("H", font); var best: [Int] = []
    for y in r.h / 3..<(2 * r.h / 3) {
        var runs: [Int] = [], run = 0
        for x in 0..<r.w { if r.gray[y * r.w + x] < 128 { run += 1 } else if run > 0 { runs.append(run); run = 0 } }
        if run > 0 { runs.append(run) }
        if runs.count == 2 { best = runs; break }
    }
    return best
}
print("font,size,cap,x,stemL,stemR,ambiguous%")
for name in fonts {
    for size in 8...32 {
        let f = CTFontCreateWithName(name as CFString, CGFloat(size), nil)
        let s = stems(f)
        let r = render("Hamburgefonstiv Next", f)
        let ink = r.gray.filter { $0 < 250 }.count
        let ambiguous = r.gray.filter { $0 > 80 && $0 < 176 }.count
        print("\(name),\(size),\(inkHeight("H", f)),\(inkHeight("x", f)),\(s.first ?? 0),\(s.last ?? 0),\(String(format: "%.1f", 100 * Double(ambiguous) / Double(max(ink, 1))))")
    }
}
