#if os(macOS)
import AppKit
import SwiftUI

/// For whoever develops Ideas: opens an agent in the project's folder. Hidden
/// unless the folder is set, so no source path is built into the app:
///     defaults write <bundle id> ideas.developer.sourceFolder /path/to/Ideas
struct SelfEditCommands: Commands {
    @AppStorage("ideas.developer.sourceFolder") private var folder = ""

    var body: some Commands {
        CommandGroup(after: .appSettings) {
            if !folder.isEmpty {
                Button("Edit…") { launch() }
                Divider()
            }
        }
    }

    private func launch() {
        let path = "'" + folder.replacingOccurrences(of: "'", with: "'\\''") + "'"
        let script = """
        #!/bin/zsh
        cd \(path) && copilot -i '/macos-iterate Work on this macOS project.'
        """
        let file = FileManager.default.temporaryDirectory
            .appending(component: UUID().uuidString).appendingPathExtension("command")
        do {
            try script.write(to: file, atomically: true, encoding: .utf8)
            try FileManager.default.setAttributes([.posixPermissions: 0o700], ofItemAtPath: file.path)
            guard let terminal = NSWorkspace.shared.urlForApplication(withBundleIdentifier: "com.apple.Terminal")
            else { throw CocoaError(.fileNoSuchFile) }
            NSWorkspace.shared.open([file], withApplicationAt: terminal, configuration: .init()) { _, error in
                if let error { NSLog("SelfEdit: %@", error.localizedDescription) }
            }
        } catch {
            NSAlert(error: error).runModal()
        }
    }
}
#endif
