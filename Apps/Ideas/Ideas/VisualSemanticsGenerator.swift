import Foundation
import FoundationModels

/// Makes VisualSemantics with Apple's on-device model: private, offline, free.
enum VisualSemanticsGenerator {
    static var isAvailable: Bool { SystemLanguageModel.default.isAvailable }

    /// Why generation is off, in a few words; nil when available.
    static var unavailableReason: String? {
        switch SystemLanguageModel.default.availability {
        case .available: nil
        case .unavailable(.modelNotReady): "Apple Intelligence is still preparing its model on this Mac."
        case .unavailable(.appleIntelligenceNotEnabled): "Turn on Apple Intelligence in System Settings."
        case .unavailable(.deviceNotEligible): "This Mac can’t run Apple’s on-device model."
        case .unavailable: "Apple’s on-device model is unavailable."
        }
    }

    @Generable
    struct PointDraft {
        @Guide(description: "One single word for this key point, no phrase")
        let term: String
        @Guide(description: "How much the note dwells on it: 1 briefly, 2 some, 3 a lot", .range(1...3))
        let weight: Int
    }

    @Generable
    struct TopicDraft {
        @Guide(description: "One single word naming the topic that gathers these key points")
        let term: String
        @Guide(description: "How much of the note this topic takes: 1 little, 2 some, 3 most", .range(1...3))
        let weight: Int
        @Guide(description: "The note's key points on this topic", .count(1...4))
        let points: [PointDraft]
    }

    @Generable
    struct Draft {
        @Guide(description: "One single word naming the note's core topic")
        let core: String
        @Guide(description: "Two to four topics that cluster the note's key points", .count(2...4))
        let topics: [TopicDraft]
    }

    private static let maxTranscriptCharacters = 6000

    /// The text rules every lab variant shares; the longest term any variant shows.
    static func instructions(maxTermCharacters: Int = 12) -> String {
        """
        You map short voice notes for a tiny black-and-white picture. Use only what the transcript says. \
        Write in the transcript's language. Every term is ONE word of at most \(maxTermCharacters) characters: \
        no phrases, no sentences, no punctuation. Find each key point of the note, name it with one word, \
        and group the key points into two to four topics. Weight each by how much the note dwells on it, \
        so the picture shows where the note's attention goes. Prefer concrete nouns; never repeat a word.
        """
    }

    static func make(for transcript: String, source: String) async throws -> VisualSemantics {
        let session = LanguageModelSession(instructions: instructions())
        let excerpt = String(transcript.prefix(maxTranscriptCharacters))
        let draft = try await session.respond(to: "Transcript:\n\(excerpt)", generating: Draft.self).content
        return VisualSemantics(
            core: draft.core,
            topics: draft.topics.map { topic in
                .init(term: topic.term, weight: topic.weight,
                      points: topic.points.map { .init(term: $0.term, weight: $0.weight) })
            },
            source: source,
            madeBy: "Apple on-device model"
        ).cleaned()
    }
}

/// Generated semantics, kept on this Mac per transcript.
enum VisualLabStore {
    private static var folder: URL? {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first?
            .appending(path: "Ideas/VisualLab", directoryHint: .isDirectory)
    }

    private static func file(_ source: String) -> URL? { folder?.appending(path: "\(source).json") }

    static func load(source: String) -> VisualSemantics? {
        guard let url = file(source), let data = try? Data(contentsOf: url) else { return nil }
        return try? JSONDecoder().decode(VisualSemantics.self, from: data)
    }

    static func save(_ semantics: VisualSemantics) {
        guard let folder, let url = file(semantics.source),
              let data = try? JSONEncoder().encode(semantics) else { return }
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try? data.write(to: url, options: .atomic)
    }
}
