import SwiftUI
#if os(iOS)
import UIKit
#endif

/// This device, for marking what exists only here: made on it (an on-device
/// transcript, insights, a reflection, a category) or no longer on the
/// Recorder. The Recorder holds the master copy of everything else.
enum ThisDevice {
    /// "Mac", "iPhone" or "iPad".
    @MainActor static var name: String {
        #if os(macOS)
        "Mac"
        #else
        UIDevice.current.userInterfaceIdiom == .pad ? "iPad" : "iPhone"
        #endif
    }

    @MainActor static var symbol: String {
        #if os(macOS)
        "laptopcomputer"
        #else
        UIDevice.current.userInterfaceIdiom == .pad ? "ipad" : "iphone"
        #endif
    }

    /// One color for "only here", everywhere.
    static let tint = Color.teal
    static let backplate = Color.teal.opacity(0.10)
}

/// "Only on this Mac", with the device's icon.
struct LocalOnlyLabel: View {
    var detail: String? = nil

    var body: some View {
        Label {
            Text(detail.map { "Only on this \(ThisDevice.name) · \($0)" } ?? "Only on this \(ThisDevice.name)")
        } icon: {
            Image(systemName: ThisDevice.symbol)
        }
        .font(.caption)
        .foregroundStyle(ThisDevice.tint)
        .fixedSize(horizontal: false, vertical: true)
        .help("Made on this \(ThisDevice.name) and not saved on the Recorder.")
    }
}

/// A section title, with the device icon when its content is only here.
struct LocalSectionHeader: View {
    let title: String
    let isLocal: Bool

    var body: some View {
        HStack(spacing: 6) {
            Text(title)
            if isLocal {
                Image(systemName: ThisDevice.symbol)
                    .foregroundStyle(ThisDevice.tint)
                    .help("Only on this \(ThisDevice.name)")
            }
        }
    }
}

extension View {
    /// Content only on this device: a tinted backplate, with the label under it.
    @ViewBuilder func localOnly(_ isLocal: Bool, detail: String? = nil) -> some View {
        if isLocal {
            VStack(alignment: .leading, spacing: 10) {
                self
                LocalOnlyLabel(detail: detail)
            }
            .padding(14)
            .background(RoundedRectangle(cornerRadius: 10).fill(ThisDevice.backplate))
            .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(ThisDevice.tint.opacity(0.25)))
        } else {
            self
        }
    }

    /// An info-sheet section's rows on the same tinted backplate (iOS; the
    /// Mac's grouped form ignores row backgrounds, so its header and footer carry the mark).
    @ViewBuilder func localOnlyRows(_ isLocal: Bool) -> some View {
        if isLocal { listRowBackground(ThisDevice.backplate) } else { self }
    }
}
