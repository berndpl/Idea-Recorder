import Foundation

/// Where a note goes as AI work: the local project it's about, and whether it
/// continues a recent session there or starts a new one. Made on this Mac from
/// its projects and sessions; never sent anywhere.
struct NoteRoute: Codable, Equatable, Sendable {
    /// The coding agent a session runs in.
    enum Tool: String, Codable, CaseIterable, Identifiable, Sendable {
        case copilot, claude, codex

        var id: String { rawValue }

        var title: String {
            switch self {
            case .copilot: "GitHub Copilot"
            case .claude: "Claude Code"
            case .codex: "OpenAI Codex"
            }
        }

        var shortTitle: String {
            switch self {
            case .copilot: "Copilot"
            case .claude: "Claude"
            case .codex: "Codex"
            }
        }

        var symbol: String {
            switch self {
            case .copilot: "chevron.left.forwardslash.chevron.right"
            case .claude: "sparkle"
            case .codex: "cube"
            }
        }
    }

    struct Project: Codable, Equatable, Hashable, Sendable {
        /// The git root (or project folder) on this Mac.
        var path: String
        var name: String
    }

    struct Session: Codable, Equatable, Sendable {
        var id: String
        var tool: Tool
        var name: String
        /// Where it runs; resuming starts there.
        var cwd: String
        var updated: Date
        /// Open in a terminal when routed: continuing brings that one forward.
        var running: Bool

        /// One line for menus, which neither wrap nor truncate: names can be raw prompts.
        var menuTitle: String {
            let flat = name.split(whereSeparator: \.isWhitespace).joined(separator: " ")
            guard flat.count > 40 else { return flat }
            let cut = flat.prefix(40)
            var word = cut.lastIndex(of: " ").map { cut[..<$0] } ?? cut
            while let last = word.last, last.isPunctuation || last.isWhitespace { word = word.dropLast() }
            return (word.isEmpty ? String(cut) : String(word)) + "…"
        }
    }

    /// Nil: not about any project ("Not a project note").
    var project: Project?
    /// Nil: a new session in the project.
    var session: Session?
    var tool: Tool
    /// 0–1; the hint and actions show only above the threshold in Settings.
    var confidence: Double
    /// Why, in a few words each: "says “Recorder”", "like “Refining Recorder Home …”".
    var reasons: [String] = []
    /// The next best projects, for picking another.
    var alternatives: [Project] = []
    /// The transcript's fingerprint; a changed transcript is routed again.
    var source: String
    /// The projects and sessions it was routed against; a changed set routes again.
    var indexSignature: String
    var madeBy: String
    var created: Date
    /// Set by hand: kept until the transcript changes.
    var corrected: Bool? = nil
    /// The note's category when routed; a new category routes again.
    var category: String? = nil

    func isShown(threshold: Double) -> Bool {
        project != nil && (corrected == true || confidence >= threshold)
    }

    /// "Continue “Name”" or "New Copilot session".
    var actionTitle: String {
        if let session { "Continue “\(session.name)”" } else { "New \(tool.shortTitle) Session" }
    }
}

/// What Processing › Routing controls; read on every routing pass.
enum RoutingSettings {
    static let toolKey = "routing.tool"
    static let thresholdKey = "routing.threshold"
    static let recentDaysKey = "routing.recentDays"
    static let defaultThreshold = 0.5

    static var tool: NoteRoute.Tool {
        UserDefaults.standard.string(forKey: toolKey).flatMap(NoteRoute.Tool.init(rawValue:)) ?? .copilot
    }

    static var threshold: Double {
        UserDefaults.standard.object(forKey: thresholdKey) as? Double ?? defaultThreshold
    }

    static var recentDays: Int {
        let days = UserDefaults.standard.integer(forKey: recentDaysKey)
        return days > 0 ? days : 120
    }
}
