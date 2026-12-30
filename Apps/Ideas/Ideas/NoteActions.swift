import Foundation
import FoundationModels

/// What a note is, what was pulled out of it, and therefore what can be done
/// with it. Made by the Recorder with its insights, or on this device for
/// notes it didn't sort; free of UI frameworks so iOS shares it.
struct NoteClassification: Codable, Equatable, Sendable {
    enum Category: String, Codable, CaseIterable, Sendable {
        case tasks, groceries, places, writing, meeting, idea

        var title: String {
            switch self {
            case .tasks: "Tasks"
            case .groceries: "Groceries"
            case .places: "Places"
            case .writing: "Writing"
            case .meeting: "Meeting prep"
            case .idea: "Idea"
            }
        }

        var systemImage: String {
            switch self {
            case .tasks: "checklist"
            case .groceries: "cart"
            case .places: "map"
            case .writing: "doc.text"
            case .meeting: "person.2"
            case .idea: "lightbulb"
            }
        }
    }

    struct ListItem: Codable, Equatable, Sendable {
        var title: String
        /// Quantity for groceries, when for tasks; empty when not said.
        var detail: String

        var line: String { detail.isEmpty ? title : "\(title) (\(detail))" }
    }

    struct Place: Codable, Equatable, Sendable {
        var name: String
        /// What to search a map for, e.g. "Fushimi Inari, Kyoto".
        var query: String
    }

    struct Writing: Codable, Equatable, Sendable {
        var kind: String
        var title: String
        var audience: String
        var keyPoints: [String]
        var draft: String
    }

    struct Meeting: Codable, Equatable, Sendable {
        var topic: String
        var when: String
        var attendees: [String]
        var agenda: [String]
        var questions: [String]
    }

    var category: Category
    var tasks: [ListItem] = []
    var groceries: [ListItem] = []
    var places: [Place] = []
    var writing: Writing?
    var meeting: Meeting?
    /// The transcript's fingerprint; a changed transcript makes it stale.
    var source: String
    var madeBy: String
    var created: Date
    /// Sorted by the Recorder (the master copy); nil when made on this device.
    var fromRecorder: Bool? = nil

    /// The Reminders list groceries go to; created when missing.
    static let groceriesList = "Groceries"
}

/// One button: the category's primary and secondary actions first, then
/// chips for other content found in the same note.
struct NoteAction: Identifiable, Hashable, Sendable {
    enum Kind: Hashable, Sendable {
        /// Adds the items to a Reminders list (nil: the default list).
        case reminders(list: String?, items: [String])
        case map
        case appleMaps
        /// Opens an LLM conversation with this prompt.
        case chat(prompt: String)
        case copy(text: String)
    }

    enum Role: Sendable { case primary, secondary, extra }

    let id: String
    let title: String
    let systemImage: String
    let role: Role
    let kind: Kind
}

extension NoteClassification {
    func actions(transcript: String) -> [NoteAction] {
        var result: [NoteAction] = []
        switch category {
        case .tasks where !tasks.isEmpty:
            result.append(remindersAction(tasks, list: nil, title: "Add to Reminders", role: .primary))
            result.append(NoteAction(id: "copy-tasks", title: "Copy Checklist", systemImage: "doc.on.doc",
                                     role: .secondary, kind: .copy(text: Self.checklist(tasks))))
        case .groceries where !groceries.isEmpty:
            result.append(NoteAction(id: "groceries", title: "Add to \(Self.groceriesList)", systemImage: "cart.badge.plus",
                                     role: .primary,
                                     kind: .reminders(list: Self.groceriesList, items: groceries.map(\.line))))
            result.append(NoteAction(id: "copy-groceries", title: "Copy List", systemImage: "doc.on.doc",
                                     role: .secondary, kind: .copy(text: Self.checklist(groceries))))
        case .places where !places.isEmpty:
            result.append(NoteAction(id: "map", title: "Show on Map", systemImage: "map", role: .primary, kind: .map))
            result.append(NoteAction(id: "apple-maps", title: "Open in Maps", systemImage: "arrow.up.forward.app",
                                     role: .secondary, kind: .appleMaps))
        case .writing:
            if let writing {
                result.append(NoteAction(id: "chat", title: "Revise in ChatGPT", systemImage: "bubble.left.and.text.bubble.right",
                                         role: .primary, kind: .chat(prompt: Self.writingPrompt(writing, transcript))))
                result.append(NoteAction(id: "copy-draft", title: "Copy Draft", systemImage: "doc.on.doc",
                                         role: .secondary, kind: .copy(text: writing.draft)))
            }
        case .meeting:
            if let meeting {
                result.append(NoteAction(id: "chat", title: "Prepare in ChatGPT", systemImage: "bubble.left.and.text.bubble.right",
                                         role: .primary, kind: .chat(prompt: Self.meetingPrompt(meeting, transcript))))
                result.append(NoteAction(id: "copy-agenda", title: "Copy Agenda", systemImage: "doc.on.doc",
                                         role: .secondary, kind: .copy(text: Self.agenda(meeting))))
            }
        default:
            break
        }
        // Other content in the same note: e.g. a meeting that also names to-dos.
        if category != .tasks, !tasks.isEmpty {
            result.append(remindersAction(tasks, list: nil, title: "Add Tasks to Reminders", role: .extra))
        }
        if category != .places, !places.isEmpty {
            result.append(NoteAction(id: "map", title: "Show Places on Map", systemImage: "map", role: .extra, kind: .map))
        }
        return result
    }

    /// One line for a notification: what the primary action would act on.
    var notificationDetail: String {
        func list(_ items: [String]) -> String {
            items.prefix(4).joined(separator: ", ") + (items.count > 4 ? " +\(items.count - 4)" : "")
        }
        switch category {
        case .tasks: return list(tasks.map(\.line))
        case .groceries: return list(groceries.map(\.line))
        case .places: return list(places.map(\.name))
        case .writing: return writing.map { $0.title.isEmpty ? $0.kind : $0.title } ?? ""
        case .meeting: return meeting?.topic ?? ""
        case .idea: return ""
        }
    }

    private func remindersAction(_ items: [ListItem], list: String?, title: String, role: NoteAction.Role) -> NoteAction {
        NoteAction(id: "reminders", title: title, systemImage: "checklist", role: role,
                   kind: .reminders(list: list, items: items.map(\.line)))
    }

    static func checklist(_ items: [ListItem]) -> String {
        items.map { "- [ ] \($0.line)" }.joined(separator: "\n")
    }

    static func agenda(_ meeting: Meeting) -> String {
        var lines = [meeting.topic]
        if !meeting.when.isEmpty { lines.append("When: \(meeting.when)") }
        if !meeting.attendees.isEmpty { lines.append("With: \(meeting.attendees.joined(separator: ", "))") }
        if !meeting.agenda.isEmpty { lines.append("\nAgenda\n" + meeting.agenda.map { "- \($0)" }.joined(separator: "\n")) }
        if !meeting.questions.isEmpty {
            lines.append("\nOpen questions\n" + meeting.questions.map { "- \($0)" }.joined(separator: "\n"))
        }
        return lines.joined(separator: "\n")
    }

    /// Long transcripts are cut so the prompt fits a URL.
    static let promptTranscriptCharacters = 3000

    static func writingPrompt(_ writing: Writing, _ transcript: String) -> String {
        """
        Help me write a \(writing.kind.isEmpty ? "text" : writing.kind)\
        \(writing.audience.isEmpty ? "" : " for \(writing.audience)"): "\(writing.title)".
        Key points:
        \(writing.keyPoints.map { "- \($0)" }.joined(separator: "\n"))

        First draft:
        \(writing.draft)

        My original voice note:
        \(transcript.prefix(promptTranscriptCharacters))

        Ask me anything that is unclear, then suggest a tighter version in my voice.
        """
    }

    static func meetingPrompt(_ meeting: Meeting, _ transcript: String) -> String {
        """
        Help me prepare for a meeting.
        \(agenda(meeting))

        My original voice note:
        \(transcript.prefix(promptTranscriptCharacters))

        Suggest a focused agenda, the questions I should ask, and what to prepare or bring. \
        Ask me what you need to know first.
        """
    }

    /// chatgpt.com starts a new conversation with `q` as the first message.
    static func chatURL(_ prompt: String) -> URL? {
        var parts = URLComponents(string: "https://chatgpt.com/")
        parts?.queryItems = [URLQueryItem(name: "q", value: prompt)]
        return parts?.url
    }
}

/// Classifies with Apple's on-device model, then extracts the payload the
/// category's actions need. Small focused requests suit the small model.
enum NoteClassifier {
    static var isAvailable: Bool { SystemLanguageModel.default.isAvailable }

    @Generable
    enum Kind {
        case tasks, groceries, places, writing, meeting, idea
    }

    @Generable
    struct Triage {
        @Guide(description: """
            What the note mainly is. tasks: to-dos or errands to remember. groceries: things to \
            buy at a shop. places: a trip, route or several specific places to visit. writing: \
            the speaker drafts or plans a text to write (a brief, post, email, article). meeting: \
            preparing for or planning a meeting, call or debrief. idea: anything else, such as \
            thoughts, ideas or reflections.
            """)
        let category: Kind
        @Guide(description: "True when the note also names concrete to-dos the speaker must do")
        let alsoHasTasks: Bool
        @Guide(description: "True when the note names at least two specific real-world places")
        let alsoHasPlaces: Bool
    }

    @Generable
    struct Grocery {
        @Guide(description: "The thing to buy, a short name such as 'Milk'")
        let name: String
        @Guide(description: "The amount, as said, such as 'two liters'; empty if not said")
        let quantity: String
    }

    @Generable
    struct GroceryDraft {
        @Guide(description: "Every thing to buy named in the note, in order, without duplicates", .maximumCount(30))
        let items: [Grocery]
    }

    @Generable
    struct ToDo {
        @Guide(description: "The action, short, starting with a verb, such as 'Call the dentist'")
        let action: String
        @Guide(description: "When it is due, as said, such as 'by Friday'; empty if no time was said")
        let due: String
    }

    @Generable
    struct ToDoDraft {
        @Guide(description: """
            Only things the speaker says they must or will do. Not places to visit, not topics to \
            discuss, not instructions or descriptions. Empty when there are none.
            """, .maximumCount(15))
        let items: [ToDo]
    }

    @Generable
    struct Stop {
        @Guide(description: "The place's name as said")
        let name: String
        @Guide(description: "A map search for it, with its city or region when known, e.g. 'Fushimi Inari, Kyoto'")
        let query: String
    }

    @Generable
    struct PlacesDraft {
        @Guide(description: "The city, region or country the places are in, if the note says; else empty")
        let area: String
        @Guide(description: "Each specific place named, in the order of the trip or as said", .maximumCount(12))
        let stops: [Stop]
    }

    @Generable
    struct WritingDraft {
        @Guide(description: "The kind of text, one or two words: brief, post, email, article, talk …")
        let kind: String
        @Guide(description: "A short working title")
        let title: String
        @Guide(description: "Who it is for, as said; empty if not said")
        let audience: String
        @Guide(description: "The key points to make", .count(2...6))
        let keyPoints: [String]
        @Guide(description: "A first draft of the text in plain prose, in the speaker's voice, under 150 words")
        let draft: String
    }

    @Generable
    struct MeetingDraft {
        @Guide(description: "What the meeting is about, a short phrase")
        let topic: String
        @Guide(description: "When it is, as said; empty if not said")
        let when: String
        @Guide(description: "People or teams named as taking part", .maximumCount(8))
        let attendees: [String]
        @Guide(description: "The points to cover", .maximumCount(8))
        let agenda: [String]
        @Guide(description: "Open questions to raise or settle", .maximumCount(6))
        let questions: [String]
    }

    private static let maxTranscriptCharacters = 6000

    static func classify(_ transcript: String) async throws -> NoteClassification {
        let excerpt = String(transcript.prefix(maxTranscriptCharacters))
        let language = ReflectionSpeech.language(of: excerpt, hint: nil)
        let languageName = Locale(identifier: "en").localizedString(forLanguageCode: language) ?? language
        func session() -> LanguageModelSession {
            LanguageModelSession(instructions: """
                You sort voice notes and pull out what can be acted on. Use only what the \
                transcript says; never invent items, names or places. Write text fields in \
                \(languageName).
                """)
        }
        let prompt = "Transcript:\n\(excerpt)"
        let triage = try await session().respond(to: prompt, generating: Triage.self).content
        var result = NoteClassification(category: category(triage.category), source: NoteInsights.fingerprint(transcript),
                                        madeBy: "Apple on-device model", created: .now)
        func toDos() async throws -> [NoteClassification.ListItem] {
            try await session().respond(to: prompt, generating: ToDoDraft.self).content.items
                .map { NoteClassification.ListItem(title: capitalized(clean($0.action)), detail: said(clean($0.due))) }
                .filter { !$0.title.isEmpty }
        }
        switch result.category {
        case .tasks: result.tasks = try await toDos()
        case .groceries:
            result.groceries = try await session().respond(to: prompt, generating: GroceryDraft.self).content.items
                .map { NoteClassification.ListItem(title: capitalized(clean($0.name)), detail: said(clean($0.quantity))) }
                .filter { !$0.title.isEmpty }
        case .places: result.places = try await places(prompt, session())
        case .writing:
            let draft = try await session().respond(to: prompt, generating: WritingDraft.self).content
            result.writing = .init(kind: clean(draft.kind), title: clean(draft.title), audience: clean(draft.audience),
                                   keyPoints: draft.keyPoints.map(clean).filter { !$0.isEmpty }, draft: draft.draft)
        case .meeting:
            let draft = try await session().respond(to: prompt, generating: MeetingDraft.self).content
            result.meeting = .init(topic: clean(draft.topic), when: clean(draft.when),
                                   attendees: draft.attendees.map(clean).filter { !$0.isEmpty },
                                   agenda: draft.agenda.map(clean).filter { !$0.isEmpty },
                                   questions: draft.questions.map(clean).filter { !$0.isEmpty })
        case .idea:
            break
        }
        // Extras are best effort: the main category stands without them.
        if triage.alsoHasPlaces, result.category != .places {
            result.places = (try? await places(prompt, session())) ?? []
        }
        // A trip's steps ("lunch at …") are its itinerary, not to-dos.
        if triage.alsoHasTasks, ![.tasks, .groceries, .places].contains(result.category) {
            // A small model tends to list the places or agenda again: drop those.
            let taken = Set((result.places.map(\.name) + (result.meeting?.agenda ?? []) + (result.meeting?.questions ?? []))
                .map { $0.lowercased() })
            result.tasks = ((try? await toDos()) ?? []).filter { item in
                !taken.contains { $0.contains(item.title.lowercased()) || item.title.lowercased().contains($0) }
            }
        }
        // A category with nothing extracted acts like a plain idea.
        if (result.category == .tasks && result.tasks.isEmpty)
            || (result.category == .groceries && result.groceries.isEmpty)
            || (result.category == .places && result.places.count < 1) {
            result.category = .idea
        }
        return result
    }

    private static func places(_ prompt: String, _ session: LanguageModelSession) async throws -> [NoteClassification.Place] {
        let draft = try await session.respond(to: prompt, generating: PlacesDraft.self).content
        let area = clean(draft.area)
        return draft.stops.map { stop in
            var query = clean(stop.query.isEmpty ? stop.name : stop.query)
            // "Nishiki Market" alone may find one elsewhere: keep the trip's city.
            if !area.isEmpty, !query.localizedCaseInsensitiveContains(area) { query += ", \(area)" }
            return NoteClassification.Place(name: clean(stop.name), query: query)
        }
        .filter { !$0.name.isEmpty }
    }

    private static func category(_ kind: Kind) -> NoteClassification.Category {
        switch kind {
        case .tasks: .tasks
        case .groceries: .groceries
        case .places: .places
        case .writing: .writing
        case .meeting: .meeting
        case .idea: .idea
        }
    }

    /// The model fills "empty if not said" fields with filler; those mean nothing.
    private static let filler: Set<String> = ["any", "some", "none", "n/a", "na", "unspecified", "not specified",
                                              "not said", "unknown", "empty", "-", "irgendwelche", "keine"]

    private static func said(_ text: String) -> String {
        filler.contains(text.lowercased()) ? "" : text
    }

    private static func capitalized(_ text: String) -> String {
        text.prefix(1).uppercased() + text.dropFirst()
    }

    private static func clean(_ text: String) -> String {
        text.trimmingCharacters(in: .whitespacesAndNewlines.union(CharacterSet(charactersIn: "-•*")))
    }
}
