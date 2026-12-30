#if os(macOS)
import AppKit
import SwiftUI

/// A project's app icon, found in its folder: an exported `AppIcon.png`, the
/// largest image of an `AppIcon.appiconset`, or an `.icns`. Projects without
/// one get their initial on a tint of their name.
@MainActor
enum ProjectIcon {
    private static var cache: [String: NSImage?] = [:]

    /// After a folder was added: icons that couldn't be read before may be now.
    static func forget() { cache = [:] }

    static func image(for path: String) -> NSImage? {
        if let cached = cache[path] { return cached }
        RoutingSources.openFolders()
        let image = find(in: URL(fileURLWithPath: path), depth: 0).map(trimmed)
        cache[path] = image
        return image
    }

    private static let skipped: Set<String> = ["node_modules", "build", "dist", "DerivedData", "Pods", "vendor",
                                               "Carthage", "tests", "docs"]

    private static func find(in folder: URL, depth: Int) -> NSImage? {
        let fm = FileManager.default
        guard let entries = try? fm.contentsOfDirectory(atPath: folder.path) else { return nil }
        for name in ["AppIcon.png", "Icon-1024.png", "icon.png"] where entries.contains(name) {
            if let image = NSImage(contentsOf: folder.appending(component: name)) { return image }
        }
        if entries.contains("AppIcon.appiconset"), let image = largest(in: folder.appending(component: "AppIcon.appiconset")) {
            return image
        }
        if let icns = entries.first(where: { $0.hasSuffix(".icns") }), let image = NSImage(contentsOf: folder.appending(component: icns)) {
            return image
        }
        guard depth < 3 else { return nil }
        // Asset catalogs sit a level or two down: App/Assets.xcassets/AppIcon.appiconset.
        let folders = entries.filter { !$0.hasPrefix(".") && !skipped.contains($0) }.sorted { lhs, rhs in
            (lhs.hasSuffix(".xcassets") ? 0 : 1, lhs) < (rhs.hasSuffix(".xcassets") ? 0 : 1, rhs)
        }
        for entry in folders {
            let child = folder.appending(component: entry)
            var isDirectory: ObjCBool = false
            guard fm.fileExists(atPath: child.path, isDirectory: &isDirectory), isDirectory.boolValue,
                  !entry.hasSuffix(".appiconset"), !entry.hasSuffix(".icon"), !entry.hasSuffix(".app") else { continue }
            if let image = find(in: child, depth: depth + 1) { return image }
        }
        return nil
    }

    private static func largest(in set: URL) -> NSImage? {
        let files = (try? FileManager.default.contentsOfDirectory(atPath: set.path)) ?? []
        let images = files.filter { $0.lowercased().hasSuffix(".png") && !$0.lowercased().contains("dark")
            && !$0.lowercased().contains("tinted") }
        let sized = images.compactMap { name -> (NSImage, CGFloat)? in
            guard let image = NSImage(contentsOf: set.appending(component: name)) else { return nil }
            let pixels = image.representations.map { CGFloat($0.pixelsWide) }.max() ?? image.size.width
            return (image, pixels)
        }
        return sized.max { $0.1 < $1.1 }?.0
    }

    /// Without the transparent margin app icons carry, so the artwork fills
    /// its square.
    private static func trimmed(_ image: NSImage) -> NSImage {
        guard let cgImage = image.cgImage(forProposedRect: nil, context: nil, hints: nil),
              let context = CGContext(data: nil, width: cgImage.width, height: cgImage.height, bitsPerComponent: 8,
                                      bytesPerRow: cgImage.width * 4, space: CGColorSpaceCreateDeviceRGB(),
                                      bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue),
              let data = context.data else { return image }
        context.draw(cgImage, in: CGRect(x: 0, y: 0, width: cgImage.width, height: cgImage.height))
        let pixels = data.bindMemory(to: UInt8.self, capacity: cgImage.width * cgImage.height * 4)
        var minX = cgImage.width, minY = cgImage.height, maxX = -1, maxY = -1
        for y in 0..<cgImage.height {
            for x in 0..<cgImage.width where pixels[(y * cgImage.width + x) * 4 + 3] > 10 {
                minX = min(minX, x); maxX = max(maxX, x)
                minY = min(minY, y); maxY = max(maxY, y)
            }
        }
        guard maxX >= minX, maxY >= minY, let full = context.makeImage(),
              let cropped = full.cropping(to: CGRect(x: minX, y: minY, width: maxX - minX + 1, height: maxY - minY + 1))
        else { return image }
        return NSImage(cgImage: cropped, size: NSSize(width: cropped.width, height: cropped.height))
    }

    /// A steady colour per project name.
    static func tint(for name: String) -> Color {
        let hue = Double(name.stableHash % 360) / 360
        return Color(hue: hue, saturation: 0.45, brightness: 0.75)
    }
}

/// The project's icon at a size: the artwork
/// filling a continuous rounded square; else its initial on its tint.
struct ProjectIconView: View {
    var project: NoteRoute.Project
    var size: CGFloat

    /// 8 pt on a 30 pt icon.
    private var radius: CGFloat { size * 8 / 30 }

    var body: some View {
        Group {
            if let image = ProjectIcon.image(for: project.path) {
                Image(nsImage: image)
                    .resizable()
                    .interpolation(.high)
                    .aspectRatio(contentMode: .fill)
            } else {
                ProjectIcon.tint(for: project.name)
                    .overlay {
                        Text(project.name.prefix(1).uppercased())
                            .font(.system(size: size * 0.5, weight: .semibold, design: .rounded))
                            .foregroundStyle(.white)
                    }
            }
        }
        .frame(width: size, height: size)
        .clipShape(RoundedRectangle(cornerRadius: radius, style: .continuous))
    }
}
#endif
