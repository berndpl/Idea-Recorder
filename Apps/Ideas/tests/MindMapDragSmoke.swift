import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

@main struct MindMapDragSmoke {
    static func main() async {
        let mark = NoteVisualMark(
            version: 1,
            metaphor: "A measured line opens into a rising arc.",
            strokes: [NoteVisualStroke(width: 3, points: [30, 150, 70, 138, 100, 110, 140, 80, 165, 54])],
            dots: [NoteVisualDot(x: 30, y: 150, radius: 4), NoteVisualDot(x: 165, y: 54, radius: 5)]
        )
        var previews = [[UInt8]]()
        var signature: CGImage?
        for style in MindMapImage.Style.allCases {
            guard let image = MindMapImage.render(style: style, center: "Evolution",
                                                  branches: ["Precision", "Captions", "Pace", "Flow", "Energy"],
                                                  mark: mark),
                  image.width == 200, image.height == 200,
                  let bytes = image.dataProvider?.data else {
                preconditionFailure("Could not render \(style.title)")
            }
            let pixels = bytes as Data
            precondition(pixels.contains(0) && pixels.contains(255))
            precondition(pixels.allSatisfy { $0 == 0 || $0 == 255 })
            let raster = Array(pixels)
            if !previews.contains(where: { $0.elementsEqual(raster) }) { previews.append(raster) }
            if style == .signature { signature = image }
        }
        precondition(previews.count == MindMapImage.Style.allCases.count, "Visual options must render distinct images")
        let drag = MindMapImage.dragProvider(for: signature!, noteNumber: 42, style: .signature)
        precondition(drag.suggestedName == "mind-map-note-42")
        precondition(drag.hasItemConformingToTypeIdentifier(UTType.png.identifier))

        await withCheckedContinuation { (done: CheckedContinuation<Void, Never>) in
            _ = drag.loadDataRepresentation(forTypeIdentifier: UTType.png.identifier) { data, error in
                precondition(error == nil, String(describing: error))
                guard let data, let source = CGImageSourceCreateWithData(data as CFData, nil),
                      let decoded = CGImageSourceCreateImageAtIndex(source, 0, nil),
                      let bytes = decoded.dataProvider?.data else {
                    preconditionFailure("Drop did not produce a PNG image")
                }
                precondition(CGImageSourceGetType(source) as String? == UTType.png.identifier)
                precondition(decoded.width == MindMapImage.size && decoded.height == MindMapImage.size)
                let pixels = bytes as Data
                precondition(pixels.contains(0) && pixels.contains(255))
                precondition(pixels.allSatisfy { $0 == 0 || $0 == 255 })
                done.resume()
            }
        }
    }
}
