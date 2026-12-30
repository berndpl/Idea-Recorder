#if os(macOS)
import Foundation
import FoundationModels
import NaturalLanguage

/// Routes a note to a local project, and to a recent session there when the
/// note continues it. Scores names said aloud, the project's own words and
/// sentence similarity; asks the on-device model only to break a close tie.
/// Everything runs on this Mac.
enum NoteRouter {
    static let madeBy = "On this Mac"
    static let madeByModel = "On this Mac · Apple on-device model"

    struct Input: Sendable {
        var title: String
        var transcript: String
        var takeaways: [String]
        var category: NoteClassification.Category?

        init(title: String = "", transcript: String, takeaways: [String] = [],
             category: NoteClassification.Category? = nil) {
            self.title = title
            self.transcript = transcript
            self.takeaways = takeaways
            self.category = category
        }

        init?(_ note: LibraryNote) {
            guard let transcript = note.transcript,
                  transcript.split(whereSeparator: \.isWhitespace).count >= 3 else { return nil }
            let insights = note.insights?.source == NoteInsights.fingerprint(transcript) ? note.insights : nil
            self.init(title: insights?.title ?? "", transcript: transcript, takeaways: insights?.takeaways ?? [],
                      category: note.classification?.category)
        }
    }

    struct Scored: Sendable {
        var project: RoutingProject
        var score: Double
        var reasons: [String]
        var session: RoutingSession?
        var sessionScore: Double
    }

    /// What the router can use; the evaluation compares them.
    struct Options: Sendable {
        var embeddings = true
        var modelTieBreak = true
    }

    // MARK: Scoring

    static func score(_ input: Input, index: RoutingIndex, options: Options = .init(), now: Date = .now) -> [Scored] {
        let raw = [input.title, input.transcript, input.takeaways.joined(separator: ". ")].joined(separator: ". ")
        let text = RoutingText.normalized(raw)
        let noteWords = Set(RoutingText.words(raw))
        let embedding = options.embeddings ? Embedder.shared.vector(raw) : nil
        let prior = categoryPrior(input.category)

        var scored: [Scored] = []
        for project in index.projects {
            var score = 0.0
            var reasons: [String] = []

            // Its name said aloud: the strongest sign. A lone everyday word
            // ("morning", "sleep") counts fully only when spoken as a name.
            var strongHit = false
            // Only an everyday word said in passing ("a little graph"): weak, whatever else agrees.
            var passingWordOnly = false
            for alias in project.strongAliases where alias.count >= 3 && RoutingText.contains(alias, in: text) {
                let asName = alias.contains(" ") || alias.contains("-") || !Vocabulary.isWord(alias)
                    || mentionedAsName(alias, in: raw)
                score += asName ? 0.6 : 0.3
                reasons.append(asName ? "says “\(displayed(alias, in: raw))”" : "mentions “\(displayed(alias, in: raw))”")
                strongHit = true
                passingWordOnly = !asName
                break
            }
            if !strongHit {
                var weakHits = 0
                var namedPart = false
                for alias in project.weakAliases where alias.count >= 4 && RoutingText.contains(alias, in: text) {
                    weakHits += 1
                    // "the Recorder", "the Ideas app": a part named as a product.
                    if !namedPart, mentionedAsName(alias, in: raw, leadingSubject: false) {
                        namedPart = true
                        reasons.insert("says “\(displayed(alias, in: raw))”", at: 0)
                    } else if weakHits == 1 {
                        reasons.append("mentions “\(displayed(alias, in: raw))”")
                    }
                }
                score += namedPart ? 0.45 + min(0.1, Double(weakHits - 1) * 0.1) : min(0.3, Double(weakHits) * 0.18)
            }

            // Its documentation's words.
            let projectWords = Set((project.strongAliases + project.weakAliases).flatMap { $0.split(separator: " ").map(String.init) })
            let shared = project.keywords.filter { noteWords.contains($0) && !projectWords.contains($0) }
            score += min(0.18, Double(shared.count) * 0.035)
            if shared.count >= 3 { reasons.append("shares “\(shared.prefix(3).joined(separator: "”, “"))”") }

            if let embedding, !project.summary.isEmpty, let summary = Embedder.shared.vector(project.summary, key: project.path) {
                score += 0.2 * clamp((Embedder.similarity(embedding, summary) - 0.45) / 0.35)
            }

            // The best matching recent session there, on topic words: the
            // project's own name is in every one of its sessions.
            var bestSession: RoutingSession?
            var bestSessionScore = 0.0
            for session in index.sessions where session.projectPath == project.path {
                let sessionScore = sessionSimilarity(noteWords: noteWords.subtracting(projectWords), embedding: embedding,
                                                     session: session, now: now)
                if sessionScore > bestSessionScore { bestSessionScore = sessionScore; bestSession = session }
            }
            if bestSessionScore > 0 { score += 0.2 * bestSessionScore }
            if let latest = index.sessions.first(where: { $0.projectPath == project.path }),
               now.timeIntervalSince(latest.updated) < 3 * 86_400 {
                score += 0.04
            }

            if passingWordOnly { score *= 0.6 }
            if isHome(project, for: input.category) {
                // Writing goes to the writing room, whatever it is about.
                score = max(score, 0) * 0.5 + 0.6
                reasons.insert("\(input.category?.title ?? "") goes to \(project.name)", at: 0)
            } else {
                score *= prior
            }
            guard score > 0.05 else { continue }
            scored.append(Scored(project: project, score: score, reasons: reasons, session: bestSession,
                                 sessionScore: bestSessionScore))
        }
        return scored.sorted { $0.score > $1.score }
    }

    /// Routes a note: the best project, if any, and new or continue.
    @concurrent static func route(_ input: Input, index: RoutingIndex, options: Options = .init(), now: Date = .now) async -> NoteRoute {
        let ranked = score(input, index: index, options: options, now: now)
        var madeBy = madeBy
        var choice = ranked.first
        var confidence = confidenceOf(ranked)

        // Close call between plausible projects: the on-device model picks.
        if options.modelTieBreak, ranked.count >= 2, ranked[0].score >= 0.35,
           ranked[0].score - ranked[1].score < 0.12, SystemLanguageModel.default.isAvailable,
           let picked = await tieBreak(input, among: ranked.prefix(3).filter { $0.score >= ranked[0].score * 0.7 }) {
            madeBy = madeByModel
            choice = picked.map { ranked[$0] }
            switch picked {
            case 0?:
                // Agreeing with the scores settles the close call.
                confidence = max(confidence, min(0.8, ranked[0].score + 0.15))
            case let other?:
                // Overruling them is a guess: it shows only on its own score.
                confidence = min(0.8, ranked[other].score)
                choice?.reasons.append("picked by the on-device model")
            case nil:
                confidence = 0
            }
        }

        let source = NoteInsights.fingerprint(input.transcript)
        guard let choice, confidence > 0 else {
            return NoteRoute(project: nil, session: nil, tool: index.tool, confidence: 0, source: source,
                             indexSignature: index.signature, madeBy: madeBy, created: now,
                             category: input.category?.rawValue)
        }
        // Continue only a session clearly about the same thing.
        let session = choice.sessionScore >= continueThreshold ? choice.session : nil
        var reasons = choice.reasons
        if let session { reasons.append("like “\(session.name.prefix(48))”") }
        return NoteRoute(
            project: .init(path: choice.project.path, name: choice.project.name),
            session: session.map { .init(id: $0.id, tool: $0.tool, name: $0.name, cwd: $0.cwd,
                                         updated: $0.updated, running: $0.running) },
            tool: index.tool, confidence: confidence, reasons: reasons,
            alternatives: ranked.filter { $0.project.path != choice.project.path }.prefix(4)
                .map { .init(path: $0.project.path, name: $0.project.name) },
            source: source, indexSignature: index.signature, madeBy: madeBy, created: now,
            category: input.category?.rawValue)
    }

    /// How sure: the top score, discounted when the runner-up is close.
    static func confidenceOf(_ ranked: [Scored]) -> Double {
        guard let top = ranked.first?.score else { return 0 }
        let second = ranked.count > 1 ? ranked[1].score : 0
        let margin = clamp((top - second) / 0.2)
        return clamp(top) * (0.65 + 0.35 * margin)
    }

    static let continueThreshold = 0.25

    /// 0–1: shared words with the session's name, checkpoints and first
    /// prompt, and sentence similarity; a little for being recent.
    static func sessionSimilarity(noteWords: Set<String>, embedding: [Double]?, session: RoutingSession, now: Date) -> Double {
        let sessionWords = Set(RoutingText.words(session.text).filter { $0.count >= 4 })
        guard !sessionWords.isEmpty else { return 0 }
        let shared = noteWords.filter { $0.count >= 4 }.intersection(sessionWords).count
        var score = min(0.6, Double(shared) * 0.12)
        if let embedding, let vector = Embedder.shared.vector(session.text, key: "session:" + session.id) {
            score += 0.4 * clamp((Embedder.similarity(embedding, vector) - 0.5) / 0.3)
        }
        let days = now.timeIntervalSince(session.updated) / 86_400
        if days < 2 { score += 0.05 }
        return clamp(score)
    }

    /// Lists and places are rarely work for a project; writing is work for
    /// the writing room rather than for what it is about.
    static func categoryPrior(_ category: NoteClassification.Category?) -> Double {
        switch category {
        case .groceries, .places: 0.3
        case .writing: 0.5
        case .meeting: 0.75
        case .tasks, .idea, nil: 1
        }
    }

    /// The project a category belongs in whatever it mentions: one named for writing.
    static func isHome(_ project: RoutingProject, for category: NoteClassification.Category?) -> Bool {
        category == .writing && RoutingText.spacedWords(project.name).split(separator: " ").contains("writing")
    }

    /// "Morning" mid-sentence rather than "morning" or a sentence's first word;
    /// or any spelling followed by "app" ("the ukulele app").
    static func mentionedAsName(_ alias: String, in raw: String, leadingSubject: Bool = true) -> Bool {
        let words = raw.split { !$0.isLetter && !$0.isNumber && $0 != "-" && $0 != "'" && $0 != "’" }
        for (offset, word) in words.enumerated() {
            let bare = word.split(separator: "'").first.map(String.init) ?? String(word)
            guard RoutingText.normalized(bare.split(separator: "’").first.map(String.init) ?? bare) == alias else { continue }
            if offset + 1 < words.count, ["app", "apps", "firmware", "project", "repo"].contains(words[offset + 1].lowercased()) {
                return true
            }
            guard word.first?.isUppercase == true else { continue }
            // "Lighthouse should …": a sentence about it, not one starting with the word.
            if leadingSubject, offset + 1 < words.count, subjectVerbs.contains(words[offset + 1].lowercased()) { return true }
            if offset == 0 { continue }
            let start = word.startIndex
            let before = raw[..<start].trimmingCharacters(in: .whitespaces)
            if let last = before.last, ".!?".contains(last) { continue }
            return true
        }
        return false
    }

    private static let subjectVerbs: Set<String> = [
        "should", "needs", "must", "could", "would", "shows", "has", "crashes", "doesn't", "doesn’t", "isn't", "isn’t",
        "sollte", "soll", "braucht", "muss", "zeigt", "hat", "könnte", "stürzt",
    ]

    /// The alias as the note spells it ("Recorder", not "recorder").
    private static func displayed(_ alias: String, in raw: String) -> String {
        let normalized = RoutingText.normalized(raw)
        guard let range = normalized.range(of: alias), normalized.count == raw.count else { return alias }
        let lower = normalized.distance(from: normalized.startIndex, to: range.lowerBound)
        let start = raw.index(raw.startIndex, offsetBy: lower)
        return String(raw[start..<raw.index(start, offsetBy: alias.count)])
    }

    static func clamp(_ value: Double) -> Double { min(1, max(0, value)) }

    // MARK: Tie-break

    @Generable
    struct Pick {
        @Guide(description: "The number of the project the note is about, or 0 if none of them", .range(0...3))
        let project: Int
    }

    /// The index into `candidates` the model picks, nil for none of them.
    private static func tieBreak(_ input: Input, among candidates: [Scored]) async -> Int?? {
        let list = candidates.enumerated().map { offset, candidate in
            "\(offset + 1). \(candidate.project.name): \(candidate.project.summary.prefix(280))"
        }.joined(separator: "\n")
        let session = LanguageModelSession(instructions: """
            You decide which of a developer's software projects a voice note is about. \
            Answer 0 when the note is not about any of them.
            """)
        let prompt = """
            Projects:
            \(list)

            Note: \(input.title)
            \(input.transcript.prefix(2500))
            """
        guard let pick = try? await session.respond(to: prompt, generating: Pick.self).content.project else { return nil }
        guard pick > 0 else { return .some(nil) }
        return pick <= candidates.count ? .some(pick - 1) : nil
    }
}

/// Whether a word is an everyday English or German word, so that a project
/// named with it ("Morning") needs more than the word to be meant.
enum Vocabulary {
    nonisolated(unsafe) private static let english = NLEmbedding.wordEmbedding(for: .english)
    nonisolated(unsafe) private static let german = NLEmbedding.wordEmbedding(for: .german)
    private static let lock = NSLock()

    static func isWord(_ word: String) -> Bool {
        lock.lock()
        defer { lock.unlock() }
        return english?.contains(word) == true || german?.contains(word) == true
    }
}

/// Apple's sentence embeddings, English and German, cached per text.
final class Embedder: @unchecked Sendable {
    static let shared = Embedder()
    private let lock = NSLock()
    private var cache: [String: [Double]] = [:]
    private var models: [NLLanguage: NLEmbedding] = [:]

    func vector(_ text: String, key: String? = nil) -> [Double]? {
        let trimmed = String(text.prefix(1200))
        let cacheKey = (key ?? "") + "|" + String(trimmed.stableHash)
        lock.lock()
        defer { lock.unlock() }
        if let cached = cache[cacheKey] { return cached.isEmpty ? nil : cached }
        let recognizer = NLLanguageRecognizer()
        recognizer.processString(trimmed)
        let language: NLLanguage = recognizer.dominantLanguage == .german ? .german : .english
        if models[language] == nil { models[language] = NLEmbedding.sentenceEmbedding(for: language) }
        // Embeddings of different languages don't compare; tag the vector.
        var vector = models[language]?.vector(for: trimmed) ?? []
        if !vector.isEmpty { vector.append(language == .german ? 1 : 0) }
        cache[cacheKey] = vector
        return vector.isEmpty ? nil : vector
    }

    /// Cosine similarity; 0 across languages.
    static func similarity(_ a: [Double], _ b: [Double]) -> Double {
        guard a.count == b.count, a.last == b.last else { return 0 }
        var dot = 0.0, na = 0.0, nb = 0.0
        for i in 0..<(a.count - 1) { dot += a[i] * b[i]; na += a[i] * a[i]; nb += b[i] * b[i] }
        guard na > 0, nb > 0 else { return 0 }
        return dot / (na.squareRoot() * nb.squareRoot())
    }
}
#endif
