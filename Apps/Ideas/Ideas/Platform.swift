import ImageIO
import SwiftUI
#if os(macOS)
import AppKit
#else
import UIKit
#endif

/// The few things the Mac and iOS do differently, so views stay shared.
enum Platform {
    /// The system's notification settings for Ideas.
    static func openNotificationSettings() {
        #if os(macOS)
        if let url = URL(string: "x-apple.systempreferences:com.apple.Notifications-Settings.extension?id=\(Bundle.main.bundleIdentifier ?? "")") {
            NSWorkspace.shared.open(url)
        }
        #else
        if let url = URL(string: UIApplication.openNotificationSettingsURLString) {
            UIApplication.shared.open(url)
        }
        #endif
    }

    static func copy(_ text: String) {
        #if os(macOS)
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(text, forType: .string)
        #else
        UIPasteboard.general.string = text
        #endif
    }

    /// Copies a note visual at its 200 × 200 point size.
    static func copy(_ image: CGImage) {
        #if os(macOS)
        NSPasteboard.general.clearContents()
        NSPasteboard.general.writeObjects([NSImage(cgImage: image, size: NSSize(width: 200, height: 200))])
        #else
        UIPasteboard.general.image = UIImage(cgImage: image)
        #endif
    }

    /// "Show in Finder" on the Mac; iOS has no Finder, so callers hide it.
    static let canReveal: Bool = {
        #if os(macOS)
        true
        #else
        false
        #endif
    }()

    static func reveal(_ file: URL) {
        #if os(macOS)
        NSWorkspace.shared.activateFileViewerSelecting([file])
        #endif
    }

    /// A screenshot at its own pixels, the same on both platforms.
    static func pixels(contentsOf file: URL) -> CGImage? {
        guard let source = CGImageSourceCreateWithURL(file as CFURL, nil) else { return nil }
        return CGImageSourceCreateImageAtIndex(source, 0, nil)
    }
}
