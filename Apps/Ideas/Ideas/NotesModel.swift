import AVFoundation
import Foundation
import OSLog
import SwiftUI

#if os(macOS)
private let routingLog = Logger(subsystem: "notes-app", category: "routing")
#endif

/// The library and everything Ideas does with it, shared by the Mac and iOS
/// apps: sync from the Recorder, audio downloads, insights, reflections and
/// playback. Views only read it and call its methods.
@MainActor @Observable
final class NotesModel: NSObject, AVAudioPlayerDelegate {
    struct FileTransfer {
        let id = UUID()
        let label: String
        let noteID: UUID?
        var progress = FileDownloadProgress()
    }

    struct WiFiReading {
        let address: URL
        let time: Date
        let wifi: RecorderDevice.WiFi

        func current(at now: Date) -> RecorderDevice.WiFi? {
            let age = now.timeIntervalSince(time)
            return age >= 0 && age < 120 ? wifi : nil
        }
    }

    // Live readings are separate from the book, which keeps the last known details on disk.
    private var wifiReadings: [String: WiFiReading] = [:]

    func wifiReading(for recorder: String, at address: String?) -> WiFiReading? {
        guard let address, let url = (try? RecorderAddress(address))?.url,
              let reading = wifiReadings[recorder], reading.address == url else { return nil }
        return reading
    }

    private let library: NoteLibrary
    /// The Recorders and their names, details and last syncs.
    private(set) var book = RecorderBook()
    /// False in tests: no transcription, insights or reflections.
    private let processes: Bool
    private var downloaded: Set<UUID> = []
    private var player: AVAudioPlayer?
    private(set) var notes: [LibraryNote] = []
    private(set) var busy = false
    private(set) var playing: UUID?
    /// The Recorder being synced right now (`KnownRecorder.id`); one at a time.
    private(set) var syncingRecorder: String?
    var syncing: Bool { syncingRecorder != nil }
    /// What a running sync is doing, e.g. "Audio 3 of 12".
    private(set) var syncProgress: String?
    private(set) var fileTransfer: FileTransfer?
    /// By Recorder, newest first.
    private(set) var screenshots: [String: [URL]] = [:]
    var errorMessage: String?
    struct SyncProblem {
        let reason: String
        let mayNeedSameNetwork: Bool
        var title: String { "Wi-Fi sync failed" }
    }

    /// The last failure by Recorder. Clear it after a successful sync on either link.
    private(set) var syncProblems: [String: SyncProblem] = [:]
    /// The note whose insights are being made right now.
    private(set) var insightsInProgress: UUID?
    private var generatingInsights = false
    /// Notes the model declined this session (guardrails, too short …): not retried until relaunch.
    private var insightsFailed: Set<UUID> = []
    /// The note whose reflection is being made right now.
    private(set) var reflectionInProgress: UUID?
    private var generatingReflections = false
    private var reflectionsFailed: Set<UUID> = []
    /// Notes a sync just brought in: their reflection is announced when ready.
    /// Older notes get theirs quietly.
    private var announceReflection: Set<UUID> = []
    /// Notes a sync just brought in whose suggested action is announced once
    /// their category is known (from the Recorder, or sorted here).
    private var announceAction: Set<UUID> = []
    /// The note whose reflection is playing.
    private(set) var playingReflection: UUID?
    /// The one OpenAI key for all Recorders.
    private let sharedKey: SharedAPIKey
    /// Per Recorder, the last four characters of the shared key offered to it since launch: each key once.
    private var keyOffered: [String: String] = [:]

    override convenience init() {
        self.init(folder: .applicationSupportDirectory.appending(component: "Ideas"), defaults: .standard, processes: true,
                  sharedKey: .keychain)
    }

    init(folder: URL, defaults: UserDefaults, processes: Bool, sharedKey: SharedAPIKey = .inMemory()) {
        library = NoteLibrary(folder: folder)
        self.processes = processes
        self.sharedKey = sharedKey
        super.init()
        do {
            notes = try library.load()
            // The version for one Recorder kept its details in the preferences.
            let device = defaults.data(forKey: "recorderDevice").flatMap { try? JSONDecoder().decode(RecorderDevice.self, from: $0) }
            try RecorderBook.backUpLibrary(in: folder)
            book = try RecorderBook.load(in: folder, hasNotes: !notes.isEmpty, device: device,
                                         deviceRead: defaults.object(forKey: "recorderDeviceRead") as? Date)
            // Written at once: what older notes belong to must not depend on later preferences.
            try book.save(in: folder)
            downloaded = Set(notes.filter { library.hasWAV($0.id) || library.hasMP3($0.id) }.map(\.id))
            for known in book.recorders { readScreenshots(of: known.id) }
        } catch {
            report(error)
            unreadable = true
        }
        Task { await processInBackground() }
    }

    /// The library or the list of Recorders couldn't be read: nothing syncs, so nothing is
    /// saved over them or sorted under the wrong Recorder.
    private var unreadable = false

    // MARK: Which Recorder a note belongs to

    func owner(of note: LibraryNote) -> String? { note.owner(legacy: book.legacyOwner) }

    /// Only this Recorder's notes, in its own order.
    func notes(of recorder: String) -> [LibraryNote] {
        notes.filter { $0.belongs(to: recorder, legacy: book.legacyOwner) }
    }

    func owner(ofScreenshot file: URL) -> String? { screenshots.first { $0.value.contains(file) }?.key }

    private func readScreenshots(of recorder: String) {
        screenshots[recorder] = library.screenshots(of: recorder, legacy: book.legacyOwner)
    }

    private func updateBook(_ recorder: String, _ change: (inout KnownRecorder) -> Void) {
        book.update(recorder, change)
        try? book.save(in: library.folder)
    }

    /// Names a Recorder on this device; an empty name brings back its own.
    func rename(_ recorder: String, to name: String) {
        do {
            try book.rename(recorder, to: name)
            try book.save(in: library.folder)
        } catch {
            errorMessage = error.localizedDescription
        }
    }

    /// Transcripts the Recorder couldn't make first, then insights (they
    /// title the note), then categories and actions, then reflections.
    func processInBackground() async {
        guard processes else { return }
        await transcribeLocally()
        await makeInsights()
        await classify()
        #if os(macOS)
        await refreshRoutingIndex(ifOlderThan: 600)
        #endif
        await makeReflections()
    }

    #if os(macOS)
    // MARK: Routing: the project and session a note is work for

    /// The projects and recent agent sessions notes are routed against.
    private(set) var routingIndex: RoutingIndex? = {
        let file = URL.applicationSupportDirectory.appending(components: "Ideas", "routing-index.json")
        return (try? Data(contentsOf: file)).flatMap { try? JSONDecoder().decode(RoutingIndex.self, from: $0) }
    }()
    private(set) var refreshingRoutingIndex = false
    private(set) var routingInProgress: UUID?
    private var routingNotes = false
    private var routingFailed: Set<UUID> = []

    /// Rereads the projects and sessions, then routes what changed. Notes are
    /// routed with the cached index meanwhile.
    func refreshRoutingIndex(ifOlderThan age: TimeInterval = 0) async {
        guard !refreshingRoutingIndex else { return }
        await route()
        // No folder was ever picked: nothing to read. An index from a version
        // that had a default folder stays in use until one is.
        guard RoutingSources.isConfigured else { return }
        if let routingIndex, routingIndex.tool == RoutingSettings.tool,
           Date.now.timeIntervalSince(routingIndex.built) < age { return }
        refreshingRoutingIndex = true
        defer { refreshingRoutingIndex = false }
        let tool = RoutingSettings.tool, days = RoutingSettings.recentDays
        let index = await Task.detached(priority: .utility) {
            RoutingScanner.build(folders: RoutingSources.openFolders(), tool: tool, recentDays: days)
        }.value
        routingIndex = index
        let file = URL.applicationSupportDirectory.appending(components: "Ideas", "routing-index.json")
        try? JSONEncoder().encode(index).write(to: file, options: .atomic)
        routingFailed = []
        await route()
    }

    /// Routes notes one at a time, newest first, without blocking the sidebar.
    func route() async {
        guard !routingNotes, let index = routingIndex else { return }
        routingNotes = true
        defer { routingNotes = false; routingInProgress = nil }
        let signature = index.signature
        var changed = false
        while let note = notes.first(where: { $0.needsRouting(signature: signature) && !routingFailed.contains($0.id) }) {
            guard let input = NoteRouter.Input(note) else { routingFailed.insert(note.id); continue }
            routingInProgress = note.id
            let route = await NoteRouter.route(input, index: index)
            routingLog.info("Note \(note.number): \(route.project?.name ?? "none", privacy: .private) \(route.confidence) \(route.reasons.joined(separator: "; "), privacy: .private) by \(route.madeBy, privacy: .public)")
            guard let i = notes.firstIndex(where: { $0.id == note.id }), notes[i].transcript == note.transcript else { continue }
            notes[i].route = route
            changed = true
        }
        if changed, !syncing { try? library.save(notes) }
    }

    /// Up to three places to take the note. The sidebar's route leads, marked;
    /// one below the threshold is offered like the next best projects, which
    /// each continue a session open there. A route from an older transcript
    /// offers nothing.
    func routeSuggestions(for note: LibraryNote) -> [RouteSuggestion] {
        guard let route = note.route, let transcript = note.transcript,
              route.source == NoteInsights.fingerprint(transcript),
              route.corrected != true || route.project != nil else { return [] }
        var suggestions: [RouteSuggestion] = []
        if let project = route.project {
            let shown = route.isShown(threshold: RoutingSettings.threshold)
            suggestions.append(.init(project: project, session: route.session, tool: route.tool, isRouted: shown))
        }
        for project in route.alternatives where !suggestions.contains(where: { $0.project == project }) {
            guard suggestions.count < 3 else { break }
            suggestions.append(.init(project: project, session: runningSession(in: project), tool: route.tool,
                                     isRouted: false))
        }
        return suggestions
    }

    /// The newest session open in a terminal in the project; resuming an old one
    /// in another project would rarely be what the note is about.
    private func runningSession(in project: NoteRoute.Project) -> NoteRoute.Session? {
        guard let index = routingIndex, index.tool == RoutingSettings.tool else { return nil }
        return index.sessions.filter { $0.projectPath == project.path && $0.running }
            .max { $0.updated < $1.updated }
            .map { .init(id: $0.id, tool: $0.tool, name: $0.name, cwd: $0.cwd, updated: $0.updated, running: true) }
    }

    /// Attaches the note to the suggestion's project, then starts or continues its session.
    /// An untranscribed note has nothing to attach a route to yet, so it's only sent.
    func launch(_ suggestion: RouteSuggestion, of note: LibraryNote, startNew: Bool = false) {
        if suggestion.isRouted, let route = note.route, route.project == suggestion.project {
            return launch(route, of: note, startNew: startNew)
        }
        // Not transcribed yet: nothing to keep a route against, so go there once.
        guard note.transcript != nil else {
            let route = NoteRoute(project: suggestion.project, session: suggestion.session, tool: suggestion.tool,
                                  confidence: 1, reasons: ["picked by you"], source: "", indexSignature: "",
                                  madeBy: "You", created: .now, corrected: true)
            return launch(route, of: note, startNew: startNew)
        }
        correctRoute(note.id, to: suggestion.project, session: suggestion.session)
        guard let route = notes.first(where: { $0.id == note.id })?.route, route.project == suggestion.project else { return }
        launch(route, of: note, startNew: startNew)
    }

    /// For picking by hand: recent sessions, newest first, each with its project.
    func pickableSessions(limit: Int = 12) -> [RouteSuggestion] {
        guard let index = routingIndex else { return [] }
        let names = Dictionary(index.projects.map { ($0.path, $0.name) }, uniquingKeysWith: { first, _ in first })
        return index.sessions.sorted { ($0.running ? 1 : 0, $0.updated) > ($1.running ? 1 : 0, $1.updated) }
            .prefix(limit)
            .map { session in
                .init(project: .init(path: session.projectPath,
                                     name: names[session.projectPath] ?? URL(fileURLWithPath: session.projectPath).lastPathComponent),
                      session: .init(id: session.id, tool: session.tool, name: session.name, cwd: session.cwd,
                                     updated: session.updated, running: session.running),
                      tool: session.tool, isRouted: false)
            }
    }

    /// For picking by hand: every project, each starting a new session.
    var pickableProjects: [RouteSuggestion] {
        (routingIndex?.projects ?? []).sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
            .map { .init(project: .init(path: $0.path, name: $0.name), session: nil, tool: RoutingSettings.tool, isRouted: false) }
    }

    /// Routes the note to another project, or to none; kept until its transcript changes.
    func correctRoute(_ id: UUID, to project: NoteRoute.Project?, session: NoteRoute.Session? = nil) {
        guard let i = notes.firstIndex(where: { $0.id == id }), let transcript = notes[i].transcript else { return }
        let previous = notes[i].route
        var alternatives = previous?.alternatives ?? []
        if let old = previous?.project { alternatives.insert(old, at: 0) }
        alternatives.removeAll { $0 == project }
        notes[i].route = NoteRoute(project: project, session: session, tool: RoutingSettings.tool, confidence: 1,
                                   reasons: ["picked by you"], alternatives: Array(alternatives.prefix(4)),
                                   source: NoteInsights.fingerprint(transcript),
                                   indexSignature: routingIndex?.signature ?? "", madeBy: "You", created: .now,
                                   corrected: true)
        try? library.save(notes)
    }

    /// Back to the router's own choice.
    func rerouteNote(_ id: UUID) {
        guard let i = notes.firstIndex(where: { $0.id == id }) else { return }
        notes[i].route = nil
        routingFailed.remove(id)
        try? library.save(notes)
        Task { await route() }
    }

    /// Starts or continues the note's session in Terminal, and says what happened.
    func launchRoute(of note: LibraryNote, startNew: Bool = false) {
        guard let route = note.shownRoute(threshold: RoutingSettings.threshold) else { return }
        launch(route, of: note, startNew: startNew)
    }

    private func launch(_ route: NoteRoute, of note: LibraryNote, startNew: Bool) {
        Task { finishLaunch(route, of: note, startNew: startNew) }
    }

    private func finishLaunch(_ route: NoteRoute, of note: LibraryNote, startNew: Bool) {
        let outcome: NoteActionRunner.Outcome
        let recording = note.transcript == nil && (library.hasWAV(note.id) || library.hasMP3(note.id))
            ? library.audio(for: note.id) : nil
        switch SessionLauncher.launch(route, note: note, startNew: startNew, recording: recording) {
        case .started:
            let what = !startNew && route.session != nil ? "Continued “\(route.session!.name)”"
                : "Started \(route.tool.shortTitle)"
            outcome = .init(message: "\(what) in \(route.project?.name ?? "Terminal")")
        case .focused:
            outcome = .init(message: "Note copied: paste it into “\(route.session?.name ?? "the session")”")
        case .failed(let reason):
            errorMessage = reason
            return
        }
        notice = outcome
        Task {
            try? await Task.sleep(for: .seconds(6))
            if notice == outcome { notice = nil }
        }
    }
    #endif

    // MARK: Deleting: the Recorder holds the master copy

    /// How many notes wait for the next sync to be deleted.
    func pendingDeletions(of recorder: String) -> Int {
        notes(of: recorder).filter { $0.deletionRequested != nil }.count
    }

    /// Marks a note for deletion; the next sync deletes it on the Recorder, and
    /// it leaves the library once the Recorder no longer lists it. A note the
    /// Recorder no longer has goes at once: there is nothing to keep in step.
    func markForDeletion(_ id: UUID) {
        guard let index = notes.firstIndex(where: { $0.id == id }) else { return }
        guard notes[index].onRecorder else { return removeFromLibrary([id]) }
        notes[index].deletionRequested = .now
        if playing == id || playingReflection == id { stopPlayback() }
        if !syncing { try? library.save(notes) }
    }

    /// Takes back a deletion that hasn't happened yet.
    func keep(_ id: UUID) {
        guard let index = notes.firstIndex(where: { $0.id == id }) else { return }
        notes[index].deletionRequested = nil
        if !syncing { try? library.save(notes) }
    }

    private func removeFromLibrary(_ ids: Set<UUID>) {
        guard !ids.isEmpty else { return }
        if let playing, ids.contains(playing) { stopPlayback() }
        if let playingReflection, ids.contains(playingReflection) { stopPlayback() }
        for note in notes where ids.contains(note.id) { library.removeFiles(for: note) }
        withAnimation(.easeOut(duration: 0.3)) { notes.removeAll { ids.contains($0.id) } }
        downloaded.subtract(ids)
        try? library.save(notes)
    }

    /// Asks the Recorder, over the paired Bluetooth link, to delete the marked
    /// notes. Each stays marked until a listing no longer has it: one the
    /// Recorder is busy with is asked for again next time.
    private func sendDeletions(of recorder: String, over link: any NoteTransport) async {
        let marked = notes(of: recorder).filter { $0.deletionRequested != nil && $0.onRecorder }
        guard !marked.isEmpty, (try? await link.open()) != nil else { return }
        for (index, note) in marked.enumerated() {
            syncProgress = "Deleting \(index + 1) of \(marked.count)"
            do {
                _ = try await link.request(BluetoothNoteTransfer.deleteCommand(note: note.number,
                                                                               createdUTC: note.createdUTC))
            } catch BluetoothNoteLink.Failure.recorder {
                continue  // Not found or changed: the listing decides. Busy: next sync.
            } catch {
                return
            }
        }
    }

    // MARK: On-device transcription

    /// The note being transcribed on this device right now.
    private(set) var transcriptionInProgress: UUID?
    private var transcribing = false
    private var transcriptionFailed: Set<UUID> = []

    /// The languages this library's notes are usually in, most common first ("de", "en").
    private var usualLanguages: [String] {
        var counts: [String: Int] = [:]
        for note in notes.prefix(40) {
            for code in (note.languages ?? "").split(separator: ",") {
                counts[code.trimmingCharacters(in: .whitespaces), default: 0] += 1
            }
        }
        return counts.filter { !$0.key.isEmpty }.sorted { $0.value > $1.value }.map(\.key)
    }

    /// Transcribes notes that still have no transcript ten minutes after recording.
    func transcribeLocally() async {
        guard !transcribing, LocalTranscriber.isAvailable else { return }
        transcribing = true
        defer { transcribing = false; transcriptionInProgress = nil }
        let waited = Date.now.addingTimeInterval(-600)
        while let note = notes.first(where: {
            $0.needsLocalTranscript && $0.deletionRequested == nil && downloaded.contains($0.id)
                && !transcriptionFailed.contains($0.id)
                && ($0.created ?? .distantPast) < waited
        }) {
            transcriptionInProgress = note.id
            do {
                let result = try await LocalTranscriber.transcribe(library.audio(for: note.id), languages: usualLanguages)
                // A running sync saves the library from disk; wait so this isn't lost.
                while syncing { try? await Task.sleep(for: .seconds(1)) }
                guard let index = notes.firstIndex(where: { $0.id == note.id }), notes[index].transcript == nil else { continue }
                if let result {
                    notes[index].transcript = result.text
                    notes[index].transcribedHere = true
                    notes[index].model = LocalTranscriber.modelName
                    notes[index].languages = result.language
                    if syncedBefore(note) {
                        announceReflection.insert(note.id)
                        announceAction.insert(note.id)
                    }
                } else {
                    notes[index].silentHere = true
                }
                try? library.save(notes)
            } catch {
                transcriptionFailed.insert(note.id)
            }
        }
    }

    /// The note being classified right now.
    private(set) var classificationInProgress: UUID?
    private var classifying = false
    private var classificationFailed: Set<UUID> = []

    /// Classifies notes one at a time, newest first.
    func classify() async {
        guard !classifying, NoteClassifier.isAvailable else { return }
        classifying = true
        defer { classifying = false; classificationInProgress = nil }
        while let note = notes.first(where: { $0.needsClassification && !classificationFailed.contains($0.id) }),
              let transcript = note.transcript {
            while generatingInsights { try? await Task.sleep(for: .seconds(1)) }
            classificationInProgress = note.id
            do {
                let classification = try await NoteClassifier.classify(transcript)
                // The Recorder's own sorting may have arrived meanwhile; it wins.
                guard let index = notes.firstIndex(where: { $0.id == note.id }),
                      notes[index].transcript == transcript,
                      notes[index].classification?.fromRecorder != true else { continue }
                notes[index].classification = classification
                if !syncing { try? library.save(notes) }
                await announceActions()
            } catch {
                classificationFailed.insert(note.id)
            }
        }
    }

    func reclassify(_ id: UUID) {
        // The Recorder's sorting is the master copy; only this device's is remade.
        guard let index = notes.firstIndex(where: { $0.id == id }),
              notes[index].classification?.fromRecorder != true else { return }
        notes[index].classification = nil
        classificationFailed.remove(id)
        try? library.save(notes)
        Task { await classify() }
    }

    /// What the last action did ("Added 5 to Groceries"), with a way back to
    /// where it went; clears itself.
    private(set) var notice: NoteActionRunner.Outcome?

    func dismissNotice() { notice = nil }

    func perform(_ action: NoteAction, on note: LibraryNote, openURL: OpenURLAction) async {
        guard let classification = note.classification else { return }
        do {
            if let outcome = try await NoteActionRunner.run(action, classification: classification, openURL: openURL) {
                // Show where it went: Reminders opens on the list it added to.
                if let target = outcome.target { openURL(target) }
                notice = outcome
                try? await Task.sleep(for: .seconds(outcome.target == nil ? 6 : 10))
                if notice == outcome { notice = nil }
            }
        } catch {
            report(error)
        }
    }

    /// Announces the primary action of notes a sync just brought in, once each
    /// has a category; notes without an action (ideas) are dropped quietly.
    private func announceActions() async {
        for id in announceAction {
            guard let note = notes.first(where: { $0.id == id }) else {
                announceAction.remove(id)
                continue
            }
            guard let classification = note.classification else { continue }
            announceAction.remove(id)
            guard ActionNotifySettings.notify, note.deletionRequested == nil,
                  let action = classification.actions(transcript: note.transcript ?? "")
                      .first(where: { $0.role == .primary }) else { continue }
            await ReflectionNotifier.shared.announce(action, for: note, detail: classification.notificationDetail)
        }
    }

    /// The note's action with this id, as its buttons offer it.
    func action(_ id: String, for noteID: UUID) -> (NoteAction, LibraryNote)? {
        guard let note = notes.first(where: { $0.id == noteID }), let classification = note.classification,
              let action = classification.actions(transcript: note.transcript ?? "").first(where: { $0.id == id })
        else { return nil }
        return (action, note)
    }

    /// Makes missing insights one note at a time, newest first, in the background.
    func makeInsights() async {
        guard !generatingInsights, NoteInsightsGenerator.isAvailable else { return }
        generatingInsights = true
        defer { generatingInsights = false; insightsInProgress = nil }
        while let note = notes.first(where: { $0.needsInsights && !insightsFailed.contains($0.id) }),
              let transcript = note.transcript {
            insightsInProgress = note.id
            do {
                let insights = try await NoteInsightsGenerator.make(for: transcript)
                guard let index = notes.firstIndex(where: { $0.id == note.id }),
                      notes[index].transcript == transcript, notes[index].canMakeLocalInsights else { continue }
                notes[index].insights = insights
                // A running sync saves the library itself and keeps these.
                if !syncing { try? library.save(notes) }
            } catch {
                insightsFailed.insert(note.id)
            }
        }
    }

    /// Makes one note's insights again.
    func remakeInsights(for id: UUID) {
        guard let index = notes.firstIndex(where: { $0.id == id }), notes[index].canMakeLocalInsights else { return }
        notes[index].insights = nil
        insightsFailed.remove(id)
        try? library.save(notes)
        Task { await makeInsights() }
    }

    /// Makes missing reflections one note at a time, newest first, after insights.
    func makeReflections() async {
        guard ReflectionSettings.automatic, !generatingReflections else { return }
        generatingReflections = true
        defer { generatingReflections = false; reflectionInProgress = nil }
        // The Recorder's reflections only need a voice; others need the on-device model.
        while let note = notes.first(where: {
            $0.needsReflection && !reflectionsFailed.contains($0.id)
                && ($0.recorderReflection != nil || ReflectionGenerator.isAvailable)
        }), let transcript = note.transcript {
            let written = note.recorderReflection
            // The on-device model does one thing at a time; insights go first.
            if written == nil { while generatingInsights { try? await Task.sleep(for: .seconds(1)) } }
            reflectionInProgress = note.id
            do {
                try library.prepare()
                var reflection = try await ReflectionGenerator.make(
                    for: transcript, languages: note.languages, audioBase: library.reflectionAudioBase(for: note.id),
                    perspective: written.map { .named($0.perspective) } ?? .selected,
                    draft: written?.draft, madeBy: written?.madeBy ?? "Apple on-device model")
                if let written {
                    reflection.fromRecorder = true
                    reflection.estimatedCostUSD = written.estimatedCostUSD
                }
                guard let index = notes.firstIndex(where: { $0.id == note.id }),
                      notes[index].transcript == transcript else { continue }
                notes[index].reflection = reflection
                if !syncing { try? library.save(notes) }
                if announceReflection.remove(note.id) != nil, ReflectionSettings.notify {
                    await ReflectionNotifier.shared.announce(notes[index])
                }
            } catch {
                reflectionsFailed.insert(note.id)
            }
        }
    }

    /// Speaks a note's reflection again in another voice, which the language keeps for later reflections.
    func revoice(_ id: UUID, voice: ReflectionVoice) async {
        guard let note = notes.first(where: { $0.id == id }), let reflection = note.reflection else { return }
        ReflectionSpeech.pick(voice, for: reflection.language)
        if playingReflection == id { stopPlayback() }
        revoicing = id
        defer { revoicing = nil }
        do {
            let audio = try await ReflectionSpeech.render(reflection.script, voice: voice, language: reflection.language,
                                                          base: library.reflectionAudioBase(for: id))
            guard let index = notes.firstIndex(where: { $0.id == id }), notes[index].reflection != nil else { return }
            notes[index].reflection?.audioFile = audio.file.lastPathComponent
            notes[index].reflection?.durationSeconds = audio.seconds
            notes[index].reflection?.voiceID = voice.id
            notes[index].reflection?.voiceName = voice.name
            if !syncing { try? library.save(notes) }
            toggleReflection(notes[index])
        } catch {
            report(error)
        }
    }

    /// The note whose reflection is being spoken in a new voice.
    private(set) var revoicing: UUID?

    /// Makes one note's reflection again.
    func remakeReflection(for id: UUID) {
        guard let index = notes.firstIndex(where: { $0.id == id }) else { return }
        if playingReflection == id { stopPlayback() }
        notes[index].reflection = nil
        reflectionsFailed.remove(id)
        try? library.save(notes)
        Task { await makeReflections() }
    }

    func reflectionAudio(for note: LibraryNote) -> URL? { library.reflectionAudio(for: note) }

    func toggleReflection(_ note: LibraryNote) {
        let shouldStart = playingReflection != note.id
        stopPlayback()
        guard shouldStart, let url = library.reflectionAudio(for: note) else { return }
        if startPlayer(url) { playingReflection = note.id }
    }

    /// From a notification's Play action: starts it, or keeps it playing.
    func playReflection(_ id: UUID) {
        guard playingReflection != id, let note = notes.first(where: { $0.id == id }) else { return }
        toggleReflection(note)
    }

    /// Notes that just came in from the Recorder; their rows glow for a moment.
    private(set) var freshlySynced: Set<UUID> = []

    /// False during a Recorder's first sync.
    private func syncedBefore(_ note: LibraryNote) -> Bool {
        owner(of: note).flatMap { book[$0]?.lastSynced } != nil
    }

    /// Shows a note the moment a sync brings it in (new, or newly transcribed).
    private func arrived(_ note: LibraryNote, after previous: UUID?) {
        withAnimation(.easeOut(duration: 0.3)) {
            if let index = notes.firstIndex(where: { $0.id == note.id }) {
                notes[index] = note
            } else {
                let at = previous.flatMap { id in notes.firstIndex { $0.id == id } }.map { $0 + 1 } ?? 0
                notes.insert(note, at: at)
            }
            freshlySynced.insert(note.id)
        }
        // Only a library that synced before announces: a first sync is a backfill.
        if note.transcript != nil, syncedBefore(note) {
            announceReflection.insert(note.id)
            announceAction.insert(note.id)
        }
        Task {
            try? await Task.sleep(for: .seconds(4))
            withAnimation(.easeOut(duration: 1.5)) { _ = freshlySynced.remove(note.id) }
        }
    }

    /// Automatic syncs pass `quiet` so a Recorder that just went to sleep doesn't raise an alert.
    /// `link`, when the Recorder is also nearby over Bluetooth, carries the
    /// deletions: the Wi‑Fi API never deletes (anyone on the network could).
    /// A few words for the status line: "timed out", "Recorder busy".
    static func shortReason(_ error: Error) -> String {
        if let error = error as? URLError {
            switch error.code {
            case .timedOut: return "Recorder too slow to answer"
            case .cannotConnectToHost, .networkConnectionLost, .notConnectedToInternet, .cannotFindHost, .dnsLookupFailed:
                return "Recorder unreachable"
            default: return error.localizedDescription
            }
        }
        if case RecorderError.httpStatus(503) = error { return "Recorder busy" }
        return error.localizedDescription
    }

    func recordSyncProblem(_ error: Error, for recorder: String) {
        let code = (error as? URLError)?.code
        if error is CancellationError || code == .cancelled { return }
        let networkErrors: Set<URLError.Code> = [.timedOut, .cannotConnectToHost, .networkConnectionLost,
                                                .notConnectedToInternet, .cannotFindHost, .dnsLookupFailed]
        let mayNeedSameNetwork = code.map { networkErrors.contains($0) } == true
        if mayNeedSameNetwork { wifiReadings[recorder] = nil }
        if case RecorderError.otherRecorder = error { wifiReadings[recorder] = nil }
        syncProblems[recorder] = SyncProblem(
            reason: Self.shortReason(error),
            mayNeedSameNetwork: mayNeedSameNetwork
        )
    }

    func sync(_ recorder: String, from address: String, quiet: Bool = false, link: (any NoteTransport)? = nil) async {
        guard !busy, !unreadable else { return }
        busy = true
        syncingRecorder = recorder
        defer { busy = false; syncingRecorder = nil; syncProgress = nil }
        var notesMerged = false
        do {
            // Read the disk copy first so an unreadable library is never replaced with an empty one.
            let previous = try library.load()
            let client = RecorderClient(address: try RecorderAddress(address))
            try await client.verify(is: recorder)
            updateBook(recorder) { $0.address = address }
            if let link { await sendDeletions(of: recorder, over: link) }
            syncProgress = "Transcripts"
            var merged = try await library.sync(with: client, of: recorder, legacy: book.legacyOwner,
                                                previous: previous) { note, previous in
                await self.arrived(note, after: previous)
            }
            // Keep insights made while this sync ran.
            let made = Dictionary(notes.compactMap { note in note.insights.map { (note.id, $0) } },
                                  uniquingKeysWith: { first, _ in first })
            for index in merged.indices where merged[index].insights == nil && merged[index].canMakeLocalInsights {
                merged[index].insights = made[merged[index].id]
            }
            let reflected = Dictionary(notes.compactMap { note in note.reflection.map { (note.id, $0) } },
                                       uniquingKeysWith: { first, _ in first })
            for index in merged.indices where merged[index].reflection == nil {
                merged[index].reflection = reflected[merged[index].id]
            }
            let classified = Dictionary(notes.compactMap { note in note.classification.map { (note.id, $0) } },
                                        uniquingKeysWith: { first, _ in first })
            for index in merged.indices where merged[index].classification == nil {
                merged[index].classification = classified[merged[index].id]
            }
            // Marks follow what is on screen, including any changed during the sync.
            let marks = Dictionary(notes.map { ($0.id, $0.deletionRequested) }, uniquingKeysWith: { first, _ in first })
            for index in merged.indices {
                if let mark = marks[merged[index].id] { merged[index].deletionRequested = mark }
            }
            // Confirmed by this listing: marked notes the Recorder no longer has.
            let gone = merged.filter {
                $0.deletionRequested != nil && !$0.onRecorder && $0.belongs(to: recorder, legacy: book.legacyOwner)
            }
            for note in gone { library.removeFiles(for: note) }
            let removed = Set(gone.map(\.id))
            merged.removeAll { removed.contains($0.id) }
            downloaded.subtract(removed)
            if let playing, removed.contains(playing) { stopPlayback() }
            if let playingReflection, removed.contains(playingReflection) { stopPlayback() }
            try library.save(merged)
            notes = merged
            notesMerged = true
            await announceActions()
            await refreshDevice(recorder, with: client)
            // Screenshots are small: fetch them before the long audio downloads,
            // which a Recorder going back to sleep can cut short.
            syncProgress = "Screenshots"
            try await trackDownload("Downloading screenshots") { progress in
                _ = try await library.syncScreenshots(with: client, of: recorder, legacy: book.legacyOwner, progress: progress)
            }
            readScreenshots(of: recorder)
            // Then every recording's audio, so notes play without the Recorder:
            // the small MP3 first where there is one, so they play soon.
            let missing = notes(of: recorder).filter { $0.onRecorder && $0.deletionRequested == nil && !downloaded.contains($0.id) }
            for (index, note) in missing.enumerated() {
                syncProgress = "Audio \(index + 1) of \(missing.count)"
                try library.prepare()
                do {
                    try await downloadAudio(note, with: client, label: "Downloading audio \(index + 1) of \(missing.count)")
                    downloaded.insert(note.id)
                } catch RecorderError.httpStatus(404) {
                    continue  // A note still being recorded or transcribed has no WAV yet.
                }
            }
            // Then the original WAV beside each MP3, so compression never loses anything.
            let originals = notes(of: recorder).filter {
                $0.onRecorder && $0.deletionRequested == nil && library.hasMP3($0.id) && !library.hasWAV($0.id)
            }
            for (index, note) in originals.enumerated() {
                syncProgress = "Original \(index + 1) of \(originals.count)"
                do {
                    try await trackDownload("Downloading original \(index + 1) of \(originals.count)", noteID: note.id) {
                        try await client.downloadAudio(for: note.number, to: library.wav(for: note.id), progress: $0)
                    }
                } catch RecorderError.httpStatus(404) {
                    continue
                }
            }
            updateBook(recorder) { $0.lastSynced = .now }
            errorMessage = nil
            syncProblems[recorder] = nil
        } catch RecorderError.httpStatus(503) where notesMerged {
            // Notes are in; another app is fetching audio. The rest comes next pass.
            updateBook(recorder) { $0.lastSynced = .now }
            syncProblems[recorder] = nil
        } catch {
            recordSyncProblem(error, for: recorder)
            if !quiet { report(error) }
        }
        Task { await processInBackground() }
    }

    func localAudio(for note: LibraryNote) -> URL? {
        downloaded.contains(note.id) ? library.audio(for: note.id) : nil
    }

    /// Reads storage and Wi‑Fi; older firmware without `/api/device` keeps the last value.
    func refreshDevice(_ recorder: String, from address: String?) async {
        guard !Task.isCancelled else { return }
        guard let address, let client = try? RecorderClient(address: RecorderAddress(address)) else {
            wifiReadings[recorder] = nil
            return
        }
        await refreshDevice(recorder, with: client)
    }

    /// The Recorder at this address, once it has said that it is the one meant: settings, networks
    /// and keys must not reach another one that got the address meanwhile.
    private func client(for recorder: String, at address: String) async throws -> RecorderClient {
        let client = RecorderClient(address: try RecorderAddress(address))
        try await client.verify(is: recorder)
        return client
    }

    private func refreshDevice(_ recorder: String, with client: RecorderClient) async {
        let device = try? await client.device()
        guard !Task.isCancelled else { return }
        guard var fresh = device, fresh.name == recorder else {
            if wifiReadings[recorder]?.address == client.address.url { wifiReadings[recorder] = nil }
            return
        }
        let read = Date.now
        wifiReadings[recorder] = WiFiReading(address: client.address.url, time: read, wifi: fresh.wifi)
        // The Recorder writes reflections from the perspective picked here.
        let picked = ReflectionPerspective.selected.id
        if let current = fresh.reflection?.perspective, current != picked,
           (try? await client.setReflectionPerspective(picked)) != nil {
            fresh.reflection = .init(perspective: picked)
        }
        updateBook(recorder) { $0.device = fresh; $0.deviceRead = read }
        await shareKey(with: recorder, device: fresh, client: client)
    }

    /// A Recorder without the key entered in Ideas, or with another one, gets it: one key for all.
    private func shareKey(with recorder: String, device: RecorderDevice, client: RecorderClient) async {
        guard let key = sharedKey.read(), let current = device.openai else { return }   // nil: firmware without keys
        let hint = SharedAPIKey.hint(of: key)
        guard !current.configured || current.hint != hint, keyOffered[recorder] != hint else { return }
        keyOffered[recorder] = hint
        do {
            try await client.verify(is: recorder)
            try await client.saveOpenAIKey(key)
        } catch { return }
        await refreshDevice(recorder, with: client)
    }

    /// Saves the station on the Recorder, then rereads its details.
    func setRadioStation(_ station: Int, on recorder: String, at address: String) async {
        do {
            let client = try await self.client(for: recorder, at: address)
            try await client.setRadioStation(station)
            await refreshDevice(recorder, with: client)
        } catch {
            errorMessage = "Couldn't change the radio station: \(error.localizedDescription)"
        }
    }

    /// Adds or changes a network on the Recorder, then rereads its details.
    /// Returns the error to show, or nil once saved.
    func saveWiFi(ssid: String, password: String, on recorder: String, at address: String) async -> String? {
        do {
            let client = try await self.client(for: recorder, at: address)
            try await client.saveWiFi(ssid: ssid, password: password)
            await refreshDevice(recorder, with: client)
            return nil
        } catch {
            return error.localizedDescription
        }
    }

    /// Saves the Recorder's OpenAI API key, then rereads its details.
    /// Returns the error to show, or nil once saved.
    func saveOpenAIKey(_ key: String, on recorder: String, at address: String) async -> String? {
        do {
            let client = try await self.client(for: recorder, at: address)
            try await client.saveOpenAIKey(key)
            sharedKey.write(key)                          // before the reread, which would hand out the old one
            await refreshDevice(recorder, with: client)
            // Show straight away whether the new key works.
            try? await client.checkOpenAIKey()
            await awaitKeyCheck(recorder, with: client)
            return nil
        } catch {
            return error.localizedDescription
        }
    }

    /// Asks the Recorder to test its key, then rereads its details.
    func checkOpenAIKey(on recorder: String, at address: String) async {
        do {
            let client = try await self.client(for: recorder, at: address)
            try await client.checkOpenAIKey()
            await awaitKeyCheck(recorder, with: client)
        } catch {
            errorMessage = "Couldn't check the API key: \(error.localizedDescription)"
        }
    }

    /// The Recorder checks in the background; reread until it has answered.
    private func awaitKeyCheck(_ recorder: String, with client: RecorderClient) async {
        for _ in 0..<15 {
            try? await Task.sleep(for: .seconds(1))
            await refreshDevice(recorder, with: client)
            if book[recorder]?.device?.openai?.checking != true { return }
        }
    }

    func removeOpenAIKey(on recorder: String, at address: String) async {
        do {
            let client = try await self.client(for: recorder, at: address)
            try await client.removeOpenAIKey()
            sharedKey.remove()                            // or the next reread would bring it back
            await refreshDevice(recorder, with: client)
        } catch {
            errorMessage = "Couldn't remove the API key: \(error.localizedDescription)"
        }
    }

    func removeWiFi(ssid: String, on recorder: String, at address: String) async {
        do {
            let client = try await self.client(for: recorder, at: address)
            try await client.removeWiFi(ssid: ssid)
            await refreshDevice(recorder, with: client)
        } catch {
            errorMessage = "Couldn't remove \(ssid): \(error.localizedDescription)"
        }
    }

    func download(_ note: LibraryNote, from address: String) async {
        guard !busy, localAudio(for: note) == nil else { return }
        busy = true
        defer { busy = false }
        do {
            guard let recorder = owner(of: note) else { return }
            let client = try await self.client(for: recorder, at: address)
            guard try await client.notes().contains(where: {
                $0.num == note.number && $0.createdUtc == note.createdUTC
            }) else {
                errorMessage = "This note is no longer listed on the Recorder. Sync to update the library."
                return
            }
            try library.prepare()
            try await downloadAudio(note, with: client, label: "Downloading audio")
            downloaded.insert(note.id)
        } catch {
            report(error)
        }
    }

    private func downloadAudio(_ note: LibraryNote, with client: RecorderClient, label: String) async throws {
        try await trackDownload(label, noteID: note.id) { progress in
            do {
                try await client.downloadCompactAudio(for: note.number, to: library.mp3(for: note.id), progress: progress)
            } catch RecorderError.httpStatus(404) {
                // No MP3 yet, or older firmware: the WAV.
                try await client.downloadAudio(for: note.number, to: library.wav(for: note.id), progress: progress)
            }
        }
    }

    private func trackDownload(_ label: String, noteID: UUID? = nil,
                               operation: (@escaping FileDownloadUpdate) async throws -> Void) async throws {
        let transfer = FileTransfer(label: label, noteID: noteID)
        let id = transfer.id
        fileTransfer = transfer
        defer { fileTransfer = nil }
        try await operation { [weak self] progress in
            DispatchQueue.main.async { [weak self] in
                guard self?.fileTransfer?.id == id else { return }
                self?.fileTransfer?.progress = progress
            }
        }
    }

    func togglePlayback(_ note: LibraryNote, url: URL) {
        let shouldStart = playing != note.id
        stopPlayback()
        guard shouldStart else { return }
        if startPlayer(url) { playing = note.id }
    }

    private func stopPlayback() {
        player?.stop()
        player = nil
        playing = nil
        playingReflection = nil
    }

    private func startPlayer(_ url: URL) -> Bool {
        do {
            #if os(iOS)
            // Keeps playing with the screen locked or another app in front.
            try AVAudioSession.sharedInstance().setCategory(.playback, mode: .spokenAudio)
            try AVAudioSession.sharedInstance().setActive(true)
            #endif
            let next = try AVAudioPlayer(contentsOf: url)
            next.delegate = self
            guard next.play() else { throw RecorderError.invalidAudio }
            player = next
            return true
        } catch {
            report(error)
            return false
        }
    }

    func audioPlayerDidFinishPlaying(_ player: AVAudioPlayer, successfully flag: Bool) {
        guard player === self.player else { return }
        self.player = nil
        playing = nil
        playingReflection = nil
        if !flag { report(RecorderError.invalidAudio) }
    }

    private func report(_ error: Error) {
        if let urlError = error as? URLError,
           [.timedOut, .cannotConnectToHost, .cannotFindHost, .networkConnectionLost, .notConnectedToInternet,
            .dnsLookupFailed].contains(urlError.code) {
            errorMessage = "Couldn’t reach the Recorder. Wake it with Switch — while it’s awake on Wi‑Fi it syncs by itself."
            return
        }
        errorMessage = error.localizedDescription
    }
}

