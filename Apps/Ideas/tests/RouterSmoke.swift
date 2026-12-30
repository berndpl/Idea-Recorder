import Foundation

// Builds a routing index from invented projects in a temporary folder, routes
// labelled sample notes, and compares the router's variants:
// names and words only, plus sentence embeddings, plus the on-device model's
// tie-break. Prints precision and coverage per confidence threshold.
//
// xcrun swiftc -parse-as-library -O tests/RouterSmoke.swift Ideas/NoteRoute.swift \
//   Ideas/RoutingIndex.swift Ideas/NoteRouter.swift Ideas/NoteActions.swift Ideas/RecorderCore.swift \
//   Ideas/Reflection.swift Ideas/VoiceAddOn.swift -o /tmp/RouterSmoke && /tmp/RouterSmoke
@main struct RouterSmoke {
    /// Expected project folder name; nil: not about any project. Soft ones
    /// may go either way and only print.
    static let samples: [(expected: String?, soft: Bool, category: NoteClassification.Category, text: String)] = [
        ("Ideas-Recorder", false, .idea, "The Recorder's home screen needs more spacing between the hero and the tiles, and the battery indicator looks off."),
        ("Ideas-Recorder", false, .idea, "In the Ideas app the sidebar should show the project icon when a note is routed to a session."),
        ("Ideas-Recorder", false, .tasks, "The recorder firmware should play a distinct sound when a note is deleted, and the e-ink screen should refresh after."),
        ("Morning", false, .idea, "For Morning I want the sessions dock to show which AI session is waiting for my input."),
        ("Tilework", false, .idea, "Tilework should support a rounded triangle shape for app icons and a softer gradient."),
        ("Lighthouse", false, .tasks, "Lighthouse should keep the last fifty tides in the menu bar instead of twenty."),
        ("LampMaker", false, .idea, "LampMaker needs better presets when it combines two shades."),
        ("Shelves", false, .idea, "In Shelves the overview should zoom to fit when it opens."),
        ("SoundGarden", false, .tasks, "SoundGarden audio playback should let me pick the voice speed."),
        ("Stretchling", false, .idea, "Stretchling should remind me every hour to stretch and show a short exercise."),
        ("Ukulele", false, .idea, "The ukulele app should show the scale degrees on the fretboard while I practice."),
        ("Ember", true, .idea, "Ember needs a simpler onboarding flow, the first screen is confusing."),
        ("Ideas-Recorder", true, .idea, "Maybe a soft enclosure for the device, something pocketable with a calm screen."),
        ("Ideas-Recorder", true, .idea, "Notes should be routed into a new AI session or an existing session after syncing, on the companion side."),
        (nil, false, .idea, "Maybe we need to generate a little graph of the decisions and sync that graph to the device."),
        (nil, false, .groceries, "Milk, eggs, butter, some basil and three lemons."),
        (nil, false, .tasks, "Remind me to call the dentist on Friday and renew my passport."),
        (nil, false, .places, "On Saturday we visit the lighthouse museum on the coast, then lunch at the harbour."),
        (nil, false, .idea, "The morning walk was great today, I want to do it again tomorrow morning."),
        (nil, false, .idea, "Went for a walk, the weather was nice and I thought about my sleep rhythm and reading more."),
        (nil, true, .tasks, "Für den Balkon muss ich noch die Samentüten vom Frühjahr sortieren."),
        ("Writing-Desk", true, .writing, "A short thank-you letter to the choir for the farewell concert."),
        ("Writing-Desk", false, .writing, "A blog post about why the Recorder moved to MP3: eight times smaller, same transcripts, faster sync."),
    ]

    /// Invented projects, each a folder with `.git` and a README, as the scanner finds them.
    static let projects: [(name: String, readme: String)] = [
        ("Ideas-Recorder", "A pocket voice recorder with an e-paper screen, its firmware, and the Ideas companion app that syncs and transcribes notes."),
        ("Morning", "A calm start page for the Mac: calendar, weather and a dock of AI sessions."),
        ("Tilework", "Draws app icons from simple geometric shapes and gradients."),
        ("Lighthouse", "A menu bar app with the tides of the nearest harbour."),
        ("LampMaker", "Designs paper lamp shades for a laser cutter."),
        ("Shelves", "Sorts books and papers into an overview you can zoom."),
        ("SoundGarden", "Generates and plays ambient audio and spoken text."),
        ("Stretchling", "Reminds you to move and shows short exercises."),
        ("Ukulele", "Chords, scales and a fretboard for practice."),
        ("Ember", "A habit tracker with a gentle onboarding."),
        ("Writing-Desk", "Drafts for posts, letters and articles."),
    ]

    static func makeProjects(in folder: URL) throws {
        for project in projects {
            let root = folder.appending(component: project.name)
            try FileManager.default.createDirectory(at: root.appending(component: ".git"), withIntermediateDirectories: true)
            try "# \(project.name)\n\n\(project.readme)\n".write(to: root.appending(component: "README.md"), atomically: true, encoding: .utf8)
        }
    }

    static func main() async {
        let started = Date()
        let folder = FileManager.default.temporaryDirectory.appending(path: "RouterSmoke-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: folder) }
        do { try makeProjects(in: folder) } catch { fatalError("Can't write the sample projects: \(error)") }
        // No days back: this Mac's own sessions stay out of the test.
        let index = RoutingScanner.build(folders: [folder], tool: .copilot, recentDays: 0)
        print("Index: \(index.projects.count) projects, \(index.sessions.count) sessions in \(String(format: "%.1f", Date().timeIntervalSince(started)))s")
        for project in index.projects where ["Ideas-Recorder", "Morning", "Ukulele"].contains(project.name) {
            print("  \(project.name): strong \(project.strongAliases) weak \(project.weakAliases.prefix(8)) keywords \(project.keywords.prefix(8))")
        }

        let variants: [(String, NoteRouter.Options)] = [
            ("names+words", .init(embeddings: false, modelTieBreak: false)),
            ("+embeddings", .init(embeddings: true, modelTieBreak: false)),
            ("+model tie-break", .init(embeddings: true, modelTieBreak: true)),
        ]
        var failures = 0
        for (name, options) in variants {
            print("\n== \(name)")
            var results: [(confidence: Double, correct: Bool, expectedProject: Bool, soft: Bool)] = []
            for sample in samples {
                let input = NoteRouter.Input(transcript: sample.text, category: sample.category)
                let route = await NoteRouter.route(input, index: index, options: options)
                let got = route.project.map { ($0.path as NSString).lastPathComponent }
                let ranked = NoteRouter.score(input, index: index, options: options).prefix(3)
                    .map { "\($0.project.name) \(String(format: "%.2f", $0.score))" }.joined(separator: ", ")
                let shown = route.isShown(threshold: RoutingSettings.defaultThreshold)
                let correct = shown ? got == sample.expected : sample.expected == nil || sample.soft
                results.append((route.project == nil ? 0 : route.confidence, got == sample.expected,
                                sample.expected != nil, sample.soft))
                let mark = correct ? "ok  " : (sample.soft ? "soft" : "MISS")
                print("\(mark) want \(sample.expected ?? "none") got \(shown ? got ?? "none" : "hidden(\(got ?? "none"))") "
                      + "conf \(String(format: "%.2f", route.confidence)) \(route.session.map { "continue “\($0.name.prefix(40))”" } ?? "new") "
                      + "[\(ranked)] \(route.reasons.joined(separator: "; "))")
            }
            print("threshold  precision  coverage")
            for threshold in stride(from: 0.4, through: 0.8, by: 0.05) {
                let shown = results.filter { $0.confidence >= threshold }
                let right = shown.filter(\.correct).count
                let wanted = results.filter { $0.expectedProject && !$0.soft }.count
                let found = shown.filter { $0.correct && $0.expectedProject && !$0.soft }.count
                print(String(format: "  %.2f      %2d/%2d      %2d/%2d", threshold, right, shown.count, found, wanted))
            }
            if name == variants.last?.0 {
                let wrongShown = results.filter { $0.confidence >= RoutingSettings.defaultThreshold && !$0.correct && !$0.soft }
                failures += wrongShown.count
            }
        }
        print(failures == 0 ? "\nRouterSmoke passed" : "\nRouterSmoke: \(failures) wrong routes shown")
    }
}
