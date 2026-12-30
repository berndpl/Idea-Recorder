#if os(macOS)
import AppKit
import Foundation

/// Starts or continues an AI session with a note in Apple Terminal.
@MainActor
enum SessionLauncher {
    enum Outcome: Equatable {
        case started
        /// Brought forward; the note is on the clipboard.
        case focused
        case failed(String)
    }

    /// What the agent is given: the note, framed as a request.
    /// A note without a transcript points at its recording instead, when there is one.
    static func prompt(for note: LibraryNote, recording: URL? = nil) -> String {
        let title = note.insights?.title ?? note.title
        let body: String
        if let transcript = note.formattedTranscript ?? note.transcript {
            body = transcript
        } else if let recording {
            body = "It isn't transcribed yet. The recording is at:\n\(recording.path)"
        } else {
            body = "It isn't transcribed yet, and its recording isn't on this Mac."
        }
        return """
            From my voice note “\(title)”. Treat it as a request for this project: \
            read the relevant code first, then do what it asks, or ask me if it's unclear.

            \(body)
            """
    }

    static func launch(_ route: NoteRoute, note: LibraryNote, startNew: Bool = false,
                       recording: URL? = nil) -> Outcome {
        guard let project = route.project else { return .failed("The note isn't routed to a project.") }
        let text = prompt(for: note, recording: recording)
        let session = startNew ? nil : route.session
        let tool = session?.tool ?? route.tool

        if let session, session.tool == .copilot, let pid = RoutingScanner.copilotSessionPID(session.id) {
            let unavailable = "This session is already running but isn't available in Apple Terminal. Close it before continuing here, or choose New Session."
            guard let tty = RoutingScanner.terminalDevice(of: pid) else { return .failed(unavailable) }
            switch focusTerminal(tty: tty) {
            case "focused":
                NSPasteboard.general.clearContents()
                guard NSPasteboard.general.setString(text, forType: .string) else {
                    return .failed("Couldn't copy the note to the clipboard.")
                }
                return .focused
            case "not-found": return .failed(unavailable)
            default: return .failed(terminalError)
            }
        }

        guard !text.utf8.contains(0) else { return .failed("The note contains a null character and can't be passed to the agent.") }
        let files = FileManager.default
        let directory = files.temporaryDirectory.appending(component: "ideas-session-\(UUID().uuidString)")
        let file = directory.appending(component: "launch.zsh")
        do {
            try files.createDirectory(at: directory, withIntermediateDirectories: false,
                                      attributes: [.posixPermissions: 0o700])
            do {
                let script = launchScript(folder: session?.cwd ?? project.path, prompt: text,
                                          tool: tool, resume: session?.id)
                try script.write(to: file, atomically: true, encoding: .utf8)
                if runInNewWindow("/bin/zsh \(shellQuoted(file.path))") { return .started }
            } catch {
                removeLaunchDirectory(directory)
                throw error
            }
            removeLaunchDirectory(directory)
            return .failed(terminalError)
        } catch {
            return .failed("Couldn't prepare the Terminal launch: \(error.localizedDescription)")
        }
    }

    static func launchScript(folder: String, prompt: String, tool: NoteRoute.Tool, resume id: String?) -> String {
        // The script is already open for reading. Remove it before starting the agent.
        """
        /bin/rm -- "$0" && /bin/rmdir -- "${0:h}" || exit 1
        cd -- \(shellQuoted(folder)) || exit 1
        p=\(shellQuoted(prompt))
        \(agentCommand(tool: tool, resume: id))

        """
    }

    private static func removeLaunchDirectory(_ directory: URL) {
        do {
            try FileManager.default.removeItem(at: directory)
        } catch {
            NSLog("Ideas: Couldn't remove temporary Terminal launch: %@", error.localizedDescription)
        }
    }

    private static let terminalError = "Couldn't control Apple Terminal. Check that Ideas can control Terminal in System Settings › Privacy & Security › Automation."

    /// The agent's own command, reading the prompt from `$p`.
    static func agentCommand(tool: NoteRoute.Tool, resume id: String?) -> String {
        switch (tool, id) {
        case (.copilot, let id?): "copilot --resume=\(shellQuoted(id)) -i \"$p\""
        case (.copilot, nil): "copilot -i \"$p\""
        case (.claude, let id?): "claude --resume \(shellQuoted(id)) \"$p\""
        case (.claude, nil): "claude \"$p\""
        case (.codex, let id?): "codex resume \(shellQuoted(id)) \"$p\""
        case (.codex, nil): "codex \"$p\""
        }
    }

    static func shellQuoted(_ text: String) -> String {
        "'" + text.replacingOccurrences(of: "'", with: "'\\''") + "'"
    }

    private static func appleScriptQuoted(_ text: String) -> String {
        "\"" + text.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"") + "\""
    }

    private static func runInNewWindow(_ command: String) -> Bool {
        run("""
            tell application "Terminal"
                do script \(appleScriptQuoted(command))
                activate
            end tell
            """) != nil
    }

    private static func focusTerminal(tty: String) -> String? {
        run("""
            tell application "Terminal"
                repeat with w in windows
                    repeat with t in tabs of w
                        if tty of t is \(appleScriptQuoted(tty)) then
                            set miniaturized of w to false
                            set selected tab of w to t
                            set index of w to 1
                            activate
                            return "focused"
                        end if
                    end repeat
                end repeat
                return "not-found"
            end tell
            """)
    }

    private static func run(_ source: String) -> String? {
        var error: NSDictionary?
        guard let script = NSAppleScript(source: source) else { return nil }
        let result = script.executeAndReturnError(&error)
        if let error { NSLog("Ideas: Terminal script failed: \(error)"); return nil }
        return result.stringValue ?? ""
    }
}
#endif
