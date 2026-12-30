import Foundation
import os

private final class Arrivals: Sendable {
    private let items = OSAllocatedUnfairLock(initialState: [(UUID, UUID?)]())

    func append(_ note: LibraryNote, after previous: UUID?) { items.withLock { $0.append((note.id, previous)) } }
    var values: [(UUID, UUID?)] { items.withLock { $0 } }
}

private final class ProgressSamples: Sendable {
    private let samples = OSAllocatedUnfairLock(initialState: [FileDownloadProgress]())

    func append(_ progress: FileDownloadProgress) { samples.withLock { $0.append(progress) } }
    var values: [FileDownloadProgress] { samples.withLock { $0 } }
}

@main struct SyncSmoke {
    static func main() async throws {
        let address = try RecorderAddress(CommandLine.arguments[1])
        let client = RecorderClient(address: address)
        let library = NoteLibrary(folder: URL(fileURLWithPath: CommandLine.arguments[2], isDirectory: true))
        for invalid in ["https://192.168.0.4", "http://192.168.0.4@google.com",
                        "http://192.168.0.4/other", "203.0.113.1", "192.168.1.1?query=1"] {
            do {
                _ = try RecorderAddress(invalid)
                preconditionFailure("Accepted an invalid Recorder address")
            } catch RecorderError.invalidAddress {}
        }

        let savedNote = LibraryNote(id: UUID(), number: 100, createdUTC: "",
                                    transcript: "A previously imported note", onRecorder: true)
        let oldPending = LibraryNote(id: UUID(), number: 26, createdUTC: "2026-12-17T00:00:00Z",
                                     transcript: nil, onRecorder: true)
        let initial = try library.load()
        precondition(initial.isEmpty)
        try library.save([savedNote, oldPending])
        let arrivals = Arrivals()
        let merged = try await library.sync(with: client, of: "Test", legacy: "Test", previous: library.load()) { arrivals.append($0, after: $1) }
        precondition(merged.count == 27 && merged[25].number == 1)
        // Note 2 has no date (recorded before the clock was set); it still imports.
        precondition(merged.first { $0.number == 2 }?.createdUTC == "")
        precondition(merged.first { $0.number == 23 }?.hasNoSpeech == true)
        precondition(merged.filter(\.hasNoSpeech).count == 1)
        // Every new note and the newly transcribed one arrive live, each after its predecessor.
        precondition(arrivals.values.count == 26 && arrivals.values[0] == (oldPending.id, nil))
        precondition(arrivals.values.dropFirst().allSatisfy { arrival in
            merged.firstIndex { $0.id == arrival.0 }.map { merged[$0 - 1].id == arrival.1 } == true
        })
        precondition(merged[0].id == oldPending.id && merged[0].transcript == "A new transcript.\n")
        precondition(merged[0].models == ["gpt-transcribe", "gpt-4o-transcribe-diarize"])
        precondition(merged[0].languages == "de,en" && merged[1].model == nil)
        // The Recorder's Markdown version comes along with its model and cost.
        precondition(merged[0].formattedTranscript == "A new transcript.\n\n- First point\n- Second point\n")
        precondition(merged[0].markdownModel == "gpt-5.4-mini" && merged[0].markdownCostUSD == 0.0021)
        precondition(merged[1].markdown == nil && merged[1].formattedTranscript == nil)
        precondition(merged[0].title == "Garden" && !merged[0].canMakeLocalInsights)
        precondition(merged[0].recorderTitle == "Garden" && savedNote.recorderTitle == nil)
        var localTitle = merged[0]
        localTitle.insights?.fromRecorder = nil
        precondition(localTitle.recorderTitle == nil)
        localTitle.insights?.fromRecorder = true
        localTitle.insights?.title = " \n "
        precondition(localTitle.recorderTitle == nil && localTitle.title == "A new transcript.")
        precondition(merged[0].insights?.fromRecorder == true && merged[0].insights?.estimatedCostUSD == 0.00052)
        precondition(merged[0].insights?.mindMapBranches == ["Herbs", "Pots", "Water", "Sun"])
        precondition(merged[0].insights?.visualMark?.isValid == true)
        precondition(merged[0].insights?.mindMapPrompt.contains("precision into flow") == true)
        precondition(merged[1].canMakeLocalInsights)
        precondition(merged.last?.id == savedNote.id && merged.last?.onRecorder == false)
        let reloaded = try library.load()
        precondition(reloaded == merged)
        var stale = reloaded
        stale[0].transcript = "Older transcript"
        stale[0].insights?.title = "Older title"
        let quiet = Arrivals()
        let refreshed = try await library.sync(with: client, of: "Test", legacy: "Test", previous: stale) { quiet.append($0, after: $1) }
        precondition(quiet.values.isEmpty, "Known transcribed notes must not glow again")
        precondition(refreshed[0] == merged[0])

        // A note stored without its date (from a busy Recorder) is repaired in
        // place, insights and all; a dated copy is kept while the date is missing.
        var undated = merged[0]
        undated = LibraryNote(id: undated.id, number: 26, createdUTC: "", transcript: undated.transcript,
                              onRecorder: true)
        let keptTwo = LibraryNote(id: UUID(), number: 2, createdUTC: "2026-12-17T00:00:00Z",
                                  transcript: nil, onRecorder: true)
        let repaired = try await library.sync(with: client, of: "Test", legacy: "Test", previous: [undated, keptTwo] + Array(merged.dropFirst()))
        precondition(repaired[0].id == undated.id && repaired[0].created != nil && repaired[0].recorderTitle == "Garden")
        precondition(repaired.filter { $0.number == 26 }.count == 1)
        precondition(repaired.first { $0.number == 2 }?.id == keptTwo.id
                         && repaired.first { $0.number == 2 }?.onRecorder == true)

        // A reflection stays through a sync and is current until the transcript changes.
        var reflected = merged
        let transcript = reflected[0].transcript ?? ""
        let words = Array(repeating: "idea", count: NoteReflection.minimumWords).joined(separator: " ")
        reflected[0].transcript = words
        precondition(reflected[0].needsReflection)
        reflected[0].reflection = NoteReflection(
            gist: "You want a garden.", intent: "Decide on herbs.", nextSteps: [], question: nil,
            script: "You want a garden. Decide on herbs.", audioFile: "x-reflection.caf",
            source: NoteInsights.fingerprint(words), madeBy: "test", created: .now)
        precondition(!reflected[0].needsReflection)
        reflected[0].transcript = transcript
        // A note that was not translated when it came is fetched again once the Recorder says it is, or no longer is.
        precondition(merged[0].translatedFrom == nil)
        var earlier = merged
        earlier[0].translated = true
        earlier[0].markdown = "Text from before"
        precondition(earlier[0].translatedFrom == "de")
        let fetchedAgain = try await library.sync(with: client, of: "Test", legacy: "Test", previous: earlier)
        precondition(fetchedAgain[0].markdown == merged[0].markdown && fetchedAgain[0].translated == nil)

        let kept = try await library.sync(with: client, of: "Test", legacy: "Test", previous: reflected)
        precondition(kept[0].reflection == reflected[0].reflection, "A sync keeps the reflection")
        precondition(kept[0].needsReflection == NoteReflection.worthReflecting(kept[0].transcript ?? ""),
                     "Another transcript makes it stale")
        precondition(library.reflectionAudio(for: kept[0]) == nil, "No file, no audio to play")
        try Data().write(to: library.folder.appending(component: "x-reflection.caf"))
        precondition(library.reflectionAudio(for: kept[0]) != nil)
        let saved = try library.load()
        precondition(saved[0].reflection == reflected[0].reflection, "Saved with the library")

        // A transcript made on this device (offline) gives way to the Recorder's.
        var offline = merged
        offline[0].transcript = "Made on the phone"
        offline[0].transcribedHere = true
        offline[0].model = LocalTranscriber.modelName
        offline[0].languages = "en"
        let replaced = try await library.sync(with: client, of: "Test", legacy: "Test", previous: offline)
        precondition(replaced[0].transcript == merged[0].transcript && replaced[0].transcribedHere == nil)
        precondition(replaced[0].models == merged[0].models && replaced[0].languages == "de,en")
        var silent = merged[1]
        silent.silentHere = true
        precondition(silent.hasNoSpeech && !silent.needsLocalTranscript && merged[1].needsLocalTranscript)
        try library.save(merged)

        // The Recorder sorts the notes it makes insights for; its sorting replaces this device's.
        let sorted = merged[0].classification
        precondition(sorted?.fromRecorder == true && sorted?.category == .writing && sorted?.meeting == nil)
        precondition(sorted?.writing?.title == "My herb garden" && sorted?.tasks.map(\.line) == ["Buy pots (by Friday)"])
        precondition(!merged[0].needsClassification && merged[0].actions.first?.id == "chat")
        var sortedHere = merged
        sortedHere[0].classification = NoteClassification(category: .idea, source: NoteInsights.fingerprint(merged[0].transcript ?? ""),
                                                          madeBy: "Apple on-device model", created: .now)
        let resorted = try await library.sync(with: client, of: "Test", legacy: "Test", previous: sortedHere)
        precondition(resorted[0].classification?.fromRecorder == true && resorted[0].classification?.category == .writing)
        // Recorder insights without actions (older firmware) leave room for sorting here.
        precondition(RecorderActions(category: "writing").classification(transcript: "x", madeBy: "m")?.category == .idea)
        precondition(RecorderActions(category: "recipe").classification(transcript: "x", madeBy: "m") == nil)

        // The Recorder found no speech: that replaces a transcript made here.
        var heard = merged
        let silentIndex = heard.firstIndex { $0.number == 23 }!
        heard[silentIndex].transcript = "Mumbled words"
        heard[silentIndex].transcribedHere = true
        heard[silentIndex].model = LocalTranscriber.modelName
        let verdict = try await library.sync(with: client, of: "Test", legacy: "Test", previous: heard)
        let silentNote = verdict.first { $0.number == 23 }!
        precondition(silentNote.transcript == nil && silentNote.transcribedHere == nil && silentNote.hasNoSpeech
                     && silentNote.model == nil)
        try library.save(merged)

        // Bluetooth: the list carries dates and transcript flags; older firmware sends neither.
        var receiver = BluetoothNoteTransfer.Receiver()
        let listing = Data("33 176172 2026-12-19T00:31:44Z 0\n29 221228 2026-12-18T08:33:27Z 1\n2 900 - 1\n7 500\n".utf8)
        _ = receiver.feed(Data("Hlist 0 \(listing.count) 0 0 0".utf8))
        _ = receiver.feed(Data("D".utf8) + Data([0, 0, 0, 0]) + listing)
        precondition(receiver.feed(Data("Eok".utf8)) == .finished)
        precondition(receiver.recordings() == [
            .init(note: 33, wavBytes: 176172, createdUTC: "2026-12-19T00:31:44Z", hasTranscript: false),
            .init(note: 29, wavBytes: 221228, createdUTC: "2026-12-18T08:33:27Z", hasTranscript: true),
            .init(note: 2, wavBytes: 900, createdUTC: "", hasTranscript: true),
            .init(note: 7, wavBytes: 500),
        ])
        var text = BluetoothNoteTransfer.Receiver()
        let textBytes = Data("Einkaufsliste: Milch".utf8)
        _ = text.feed(Data("Htext 29 \(textBytes.count) 0 0 0".utf8))
        _ = text.feed(Data("D".utf8) + Data([0, 0, 0, 0]) + textBytes)
        precondition(text.feed(Data("Eok".utf8)) == .finished && text.text() == "Einkaufsliste: Milch")
        // "delete" answers with "ok" alone, no header.
        var deleted = BluetoothNoteTransfer.Receiver()
        precondition(deleted.feed(Data("Eok".utf8)) == .finished)
        precondition(String(decoding: BluetoothNoteTransfer.deleteCommand(note: 7, createdUTC: ""), as: UTF8.self) == "delete 7 -")

        // A deletion mark survives a sync while the Recorder still lists the note;
        // once it doesn't, the sync reports it gone (the app then drops it).
        var marked = merged
        marked[0].deletionRequested = .now
        marked.append(LibraryNote(id: UUID(), number: 90, createdUTC: "2026-12-17T00:00:00Z", transcript: "Gone",
                                  onRecorder: true, deletionRequested: .now))
        let afterMark = try await library.sync(with: client, of: "Test", legacy: "Test", previous: marked)
        precondition(afterMark[0].deletionRequested != nil && afterMark[0].onRecorder)
        precondition(afterMark.first { $0.number == 90 }.map { $0.deletionRequested != nil && !$0.onRecorder } == true)
        try library.save(merged)

        var notReady = BluetoothNoteTransfer.Receiver()
        precondition(notReady.feed(Data("Eerror not ready".utf8)) == .failed(.recorder("not ready")))

        // Offline transcription keeps the transcript written in its own language,
        // even when another language's recognizer is slightly surer (note 22).
        let english = LocalTranscriber.Result(text: "All right, so I want to prepare a brief for another meeting tomorrow.",
                                              language: "en", confidence: 0.72)
        let germanGuess = LocalTranscriber.Result(text: "Alright, so I wantis I want to prepar for another Meeting tomorrow.",
                                                  language: "de", confidence: 0.74)
        precondition(LocalTranscriber.pick([germanGuess, english]) == english)
        let german = LocalTranscriber.Result(text: "Ich muss morgen noch Milch, Eier und Butter kaufen.",
                                             language: "de", confidence: 0.97)
        precondition(LocalTranscriber.pick([english, german]) == german)

        // The MP3 comes first where the Recorder has one; the WAV stays the one played.
        try await client.downloadCompactAudio(for: 26, to: library.mp3(for: oldPending.id))
        precondition(library.hasMP3(oldPending.id) && library.audio(for: oldPending.id) == library.mp3(for: oldPending.id))
        do {
            try await client.downloadCompactAudio(for: 25, to: library.mp3(for: savedNote.id))
            preconditionFailure("Expected 404 without an MP3")
        } catch RecorderError.httpStatus(404) {}
        let audio = library.wav(for: oldPending.id)
        let progress = ProgressSamples()
        try await client.downloadAudio(for: 26, to: audio, progress: progress.append)
        let bytes = try Data(contentsOf: audio)
        precondition(bytes.count == 46 + 128 * 1024)
        precondition(progress.values.contains {
            $0.total == Int64(bytes.count) && $0.received > 0 && $0.received < Int64(bytes.count)
        }, "Expected an intermediate sample, got \(progress.values)")
        precondition(progress.values.last?.fraction == 1)
        precondition(library.audio(for: oldPending.id) == audio, "The original WAV plays once it is here")
        do {
            try await client.downloadAudio(for: 1, to: library.audio(for: savedNote.id), progress: { _ in })
            preconditionFailure("Followed a redirect for audio")
        } catch RecorderError.httpStatus(302) {}

        // Screenshots: unsafe names are dropped; a second sync copies nothing new.
        let added = try await library.syncScreenshots(with: client, of: "Test", legacy: "Test")
        precondition(added == 2)
        precondition(library.screenshots(of: "Test", legacy: "Test").map(\.lastPathComponent)
                     == ["screenshot-0002-20261217-1352-note-16-menu.png", "screenshot-0001.png"])
        let again = try await library.syncScreenshots(with: client, of: "Test", legacy: "Test")
        precondition(again == 0)

        // Names say what was captured, and when.
        let named = ScreenshotInfo(fileName: "screenshot-0015-20261217-1352-note-16-menu.png")
        precondition(named.number == 15 && named.noteNumber == 16)
        let parts = Calendar.current.dateComponents([.year, .month, .day, .hour, .minute], from: named.captured!)
        precondition(parts.year == 2026 && parts.month == 12 && parts.day == 17 && parts.hour == 13 && parts.minute == 52)
        precondition(named.title { $0 == 16 ? "Groceries" : nil } == "Groceries · Menu")
        precondition(ScreenshotInfo(fileName: "screenshot-0003-settings-sound.png").title() == "Settings · Sound")
        precondition(ScreenshotInfo(fileName: "screenshot-0003-settings-sound.png").captured == nil)
        let old = ScreenshotInfo(fileName: "screenshot-0001.png")
        precondition(old.number == 1 && old.context.isEmpty && old.title() == "Screenshot 1")
        precondition(!RemoteScreenshot.isValid("screenshot-0001-.png"))
        precondition(!RemoteScreenshot.isValid("screenshot-0001-Note.png"))
    }
}
