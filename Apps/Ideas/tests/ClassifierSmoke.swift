import Foundation

// Classifies sample transcripts with the real on-device model and checks the
// category and that each category's actions have their payload.
// Usage: ClassifierSmoke [transcript.txt …]   (files print only, no checks)
@main struct ClassifierSmoke {
    static let samples: [(String, NoteClassification.Category, String)] = [
        ("groceries", .groceries, "Okay groceries: two liters of milk, a dozen eggs, butter, some basil and three lemons."),
        ("tasks", .tasks, """
            Things I need to do this week. Renew my passport by Friday, call the dentist to move the \
            appointment, and send the invoice to Sarah tomorrow.
            """),
        ("trip", .places, """
            For the Kyoto day trip: start early at Fushimi Inari, then Kiyomizu-dera, lunch at Nishiki \
            Market, and end the day in Arashiyama at the bamboo grove.
            """),
        ("writing", .writing, """
            I want to write a short LinkedIn post for my team about why we moved the recorder to MP3. \
            The point is that it's eight times smaller, transcription quality stayed the same, and sync \
            is much faster. Keep it light, maybe end with a question about what they'd compress next.
            """),
        ("meeting", .meeting, """
            Prep for the design review with Anna and the hardware team on Thursday. I want to cover the \
            enclosure, battery life results and the button layout. Open question is whether we drop the \
            second button, and who owns the firmware schedule.
            """),
        ("idea", .idea, """
            Just a thought: maybe the recorder should feel more like a pocket notebook than a gadget. \
            Soft materials, a calm screen, nothing that blinks for attention.
            """),
    ]

    static func main() async throws {
        guard NoteClassifier.isAvailable else {
            print("SKIP: Apple on-device model unavailable")
            return
        }
        var failures = 0
        func check(_ ok: Bool, _ label: String) { if !ok { failures += 1; print("FAIL \(label)") } }
        var inputs = samples.map { ($0.0, Optional($0.1), $0.2) }
        for path in CommandLine.arguments.dropFirst() {
            inputs.append((URL(filePath: path).lastPathComponent, nil, try String(contentsOfFile: path, encoding: .utf8)))
        }
        for (name, expected, transcript) in inputs {
            let start = ContinuousClock.now
            let result = try await NoteClassifier.classify(transcript)
            let seconds = start.duration(to: .now).components.seconds
            let actions = result.actions(transcript: transcript)
            print("\(name): \(result.category.title) in \(seconds) s → " + actions.map(\.title).joined(separator: " · "))
            for item in result.groceries { print("   • \(item.line)") }
            for item in result.tasks { print("   ☐ \(item.line)") }
            for place in result.places { print("   📍 \(place.name) [\(place.query)]") }
            if let writing = result.writing { print("   ✎ \(writing.kind): \(writing.title) — \(writing.keyPoints.count) points") }
            if let meeting = result.meeting {
                print("   👥 \(meeting.topic) · \(meeting.when) · \(meeting.attendees) · \(meeting.agenda.count) agenda")
            }
            guard let expected else { continue }
            check(result.category == expected, "\(name): expected \(expected.title)")
            if expected != .idea {
                check(actions.first?.role == .primary, "\(name): has a primary action")
                check(actions.count >= 2, "\(name): has a secondary action")
            }
            switch expected {
            case .groceries:
                check(result.groceries.count >= 4, "\(name): grocery items")
                check(!result.groceries.contains { ["any", "some"].contains($0.detail.lowercased()) }, "\(name): no filler")
            case .tasks: check(result.tasks.count >= 3, "\(name): task items")
            case .places:
                check(result.places.count >= 3, "\(name): places")
                check(result.tasks.isEmpty, "\(name): a trip's steps are not tasks")
            case .writing: check(result.writing?.draft.isEmpty == false, "\(name): draft")
            case .meeting: check(result.meeting?.agenda.isEmpty == false, "\(name): agenda")
            case .idea: check(actions.isEmpty, "\(name): no actions")
            }
        }
        // Prompts fit a URL and carry the payload.
        let meeting = NoteClassification.Meeting(topic: "Review", when: "Thursday", attendees: ["Anna"],
                                                 agenda: ["Battery"], questions: ["Drop a button?"])
        let prompt = NoteClassification.meetingPrompt(meeting, String(repeating: "word ", count: 2000))
        check(prompt.contains("Battery") && prompt.count < 4000, "meeting prompt")
        check(NoteClassification.chatURL(prompt)?.absoluteString.hasPrefix("https://chatgpt.com/?q=") == true, "chat URL")
        print(failures == 0 ? "ClassifierSmoke passed" : "ClassifierSmoke: \(failures) failed")
        if failures > 0 { exit(1) }
    }
}
