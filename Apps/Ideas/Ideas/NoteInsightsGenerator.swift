import Foundation
import FoundationModels

/// Makes NoteInsights with Apple's on-device model: private, offline, no API key.
enum NoteInsightsGenerator {
    static var isAvailable: Bool { SystemLanguageModel.default.isAvailable }

    @Generable
    struct Draft {
        @Guide(description: "One short, specific term for the note, ideally 4 to 10 characters on the Recorder screen. Use two short words only if needed for clarity.")
        let title: String
        @Guide(description: """
            Exactly three key takeaways: distilled insights in your own words, each one short \
            sentence. Do not quote the transcript.
            """, .count(3))
        let takeaways: [String]
        @Guide(description: """
            The broader field or theme the note belongs to, one to three words. It must be more \
            general than the title and must not repeat the title.
            """)
        let topic: String
        @Guide(description: "One short, specific term for the central idea, ideally 4 to 10 characters. Use two short words only if needed for clarity.")
        let centralIdea: String
        @Guide(description: "Four to six ideas that branch from the central idea, one or two words each",
               .count(4...6))
        let connectedIdeas: [String]
    }

    /// The model's context is small; long notes are summarised from their start.
    private static let maxTranscriptCharacters = 6000

    static func make(for transcript: String) async throws -> NoteInsights {
        let excerpt = String(transcript.prefix(maxTranscriptCharacters))
        var draft = try await draft(for: excerpt)
        // A topic that only repeats the title says nothing more: ask once again.
        if draft.topic.caseInsensitiveCompare(draft.title) == .orderedSame {
            draft = (try? await self.draft(for: excerpt)) ?? draft
        }
        return NoteInsights(
            title: capitalizedFirst(draft.title),
            takeaways: draft.takeaways.map { $0.trimmingCharacters(in: .whitespacesAndNewlines) },
            topic: capitalizedFirst(draft.topic),
            mindMapPrompt: NoteInsights.prompt(center: capitalizedFirst(draft.centralIdea),
                                               branches: draft.connectedIdeas.map(capitalizedFirst)),
            mindMapCenter: capitalizedFirst(draft.centralIdea),
            mindMapBranches: draft.connectedIdeas.map(capitalizedFirst),
            source: NoteInsights.fingerprint(transcript),
            madeBy: "Apple on-device model")
    }

    private static func draft(for excerpt: String) async throws -> Draft {
        let session = LanguageModelSession(instructions: """
            You distil short voice notes. Use only what the transcript says. \
            Write in the transcript's language.
            """)
        return try await session.respond(to: "Transcript:\n\(excerpt)", generating: Draft.self).content
    }

    /// "idea recorder" → "Idea recorder"; the rest keeps the model's casing.
    private static func capitalizedFirst(_ text: String) -> String {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines.union(.punctuationCharacters))
        return trimmed.prefix(1).uppercased() + trimmed.dropFirst()
    }
}
