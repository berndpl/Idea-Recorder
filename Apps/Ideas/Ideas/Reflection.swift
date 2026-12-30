import AVFoundation
#if os(macOS)
import AppKit
#else
import UIKit
#endif
import Foundation
import FoundationModels
import NaturalLanguage

/// A short spoken take on a note: what it is about, what you are after, what
/// to do next and something to think about. Made on this device only (Apple's
/// on-device model and voices); free of AppKit so iOS can share it.
struct NoteReflection: Codable, Equatable, Sendable {
    var gist: String
    var intent: String
    var nextSteps: [String]
    var question: String?
    /// What is spoken: the parts above as plain sentences.
    var script: String
    /// The spoken version's file name in the library folder, and its voice;
    /// nil when no voice was available.
    var audioFile: String?
    var voiceID: String?
    var voiceName: String?
    var language: String?
    var durationSeconds: Double?
    /// The transcript's fingerprint; a changed transcript makes it stale.
    var source: String
    var madeBy: String
    var created: Date
    /// The perspective it was written from (ReflectionPerspective.id); nil: the first prototype's.
    var perspective: String?
    /// Written by the Recorder (the master copy) and only spoken here.
    var fromRecorder: Bool? = nil
    var estimatedCostUSD: Double? = nil

    /// Fewer words than this carry too little to reflect on.
    static let minimumWords = 25

    static func worthReflecting(_ transcript: String) -> Bool {
        transcript.split(whereSeparator: \.isWhitespace).count >= minimumWords
    }

    /// Plain spoken sentences: no lists, markdown or emoji survive.
    static func script(gist: String, intent: String, nextSteps: [String], question: String?) -> String {
        ([gist, intent] + nextSteps + [question ?? ""])
            .map(sentence)
            .filter { !$0.isEmpty }
            .joined(separator: " ")
    }

    /// A question always ends with a question mark, so the voice lifts at the end.
    static func question(_ text: String) -> String {
        var line = sentence(text)
        guard line.contains(where: \.isLetter) else { return "" }
        guard line.last != "?" else { return line }
        if ".!…".contains(line.last!) { line.removeLast() }
        return line + "?"
    }

    static func sentence(_ text: String) -> String {
        var line = text
            .replacingOccurrences(of: #"[*_#`>\[\]]"#, with: "", options: .regularExpression)
            .replacingOccurrences(of: #"^\s*(?:[-•–]|\d+[.)])\s*"#, with: "", options: .regularExpression)
            .unicodeScalars.filter { !($0.properties.isEmoji && $0.value > 0x2000) && $0.value != 0xFE0F }
            .reduce(into: "") { $0.unicodeScalars.append($1) }
            .trimmingCharacters(in: .whitespacesAndNewlines)
        line = line.replacingOccurrences(of: #"\s+"#, with: " ", options: .regularExpression)
            .replacingOccurrences(of: #"\s+([.,!?…])"#, with: "$1", options: .regularExpression)
            .replacingOccurrences(of: #"([?!.])\1+"#, with: "$1", options: .regularExpression)
        // The small model sometimes starts a second sentence in lower case ("… bauen. du musst").
        line = capitalizingSentences(line)
        guard let last = line.last else { return "" }
        if !".!?…".contains(last) { line += "." }
        return line.prefix(1).uppercased() + line.dropFirst()
    }

    private static func capitalizingSentences(_ text: String) -> String {
        let abbreviations = ["z.B.", "e.g.", "i.e.", "d.h.", "u.a.", "bzw.", "ca.", "etc.", "vs."]
        var result = ""
        var sawEnd = false, sawSpace = false
        for character in text {
            if sawEnd, sawSpace, character.isLetter,
               !abbreviations.contains(where: { result.trimmingCharacters(in: .whitespaces).hasSuffix($0) }) {
                result += character.uppercased()
                sawEnd = false
                continue
            }
            if ".!?".contains(character) { sawEnd = true; sawSpace = false }
            else if character.isWhitespace { sawSpace = sawEnd }
            else { sawEnd = false }
            result.append(character)
        }
        return result
    }

    /// The prompt's own language request, sometimes echoed back as a step.
    static func isPromptEcho(_ text: String) -> Bool {
        text.range(of: #"^\s*(Reflect|Write)( it)? in [A-Z][a-z]+"#, options: .regularExpression) != nil
    }
}

/// A point of view a reflection is written from: the session's instructions and
/// what each of the four spoken parts holds. Chosen in Settings.
struct ReflectionPerspective: Codable, Hashable, Identifiable, Sendable {
    var id: String
    var name: String
    var tagline: String
    var instructions: String
    var opening: String
    var insight: String
    var nextSteps: String
    var question: String

    static let defaultID = "classic"
    /// Any perspective by id, including retired ones, for labelling stored reflections.
    static func named(_ id: String?) -> ReflectionPerspective {
        (all + [classic]).first { $0.id == id } ?? all[0]
    }

    /// Settings › Reflections › Perspective.
    static let selectedKey = "ideas.reflections.perspective"
    static var selected: ReflectionPerspective {
        let id = UserDefaults.standard.string(forKey: selectedKey)
        return all.first { $0.id == id } ?? all[0]
    }

    /// The perspectives offered in Settings; the first is the default. Chosen from seven
    /// expert-written prompts, ranked blind on real notes run through the on-device model.
    static let all: [ReflectionPerspective] = [classic, stressTest, status]

    /// What the plan rests on, and what if it didn't hold.
    static let stressTest = ReflectionPerspective(
        id: "pressure-test", name: "Stress Test", tagline: "What could break, and plan B",
        instructions: """
            You are a calm thinking partner who tests a voice note; your words are read aloud. \
            Always speak to the speaker as "you". Use only what the transcript says and never add \
            details. Never repeat their sentences; say everything fresh and short. Ignore false \
            starts and recognition errors. Plain sentences: no lists, quotes or dashes. For a \
            simple list or errand, keep it short and leave the question empty.
            """,
        opening: "One sentence of at most 20 words, in fresh words, on what the speaker is aiming for.",
        insight: """
            At most two short sentences, 30 words in total: one thing the speaker said must work, \
            or sounded unsure about, and what rests on it. Only something the note names.
            """,
        nextSteps: """
            Zero or one short step, at most 12 words, starting with a verb, that would show early \
            whether that one thing works.
            """,
        question: """
            One open question of at most 20 words about that one thing not working, and what the \
            speaker would do then. Vary the wording; end with a question mark.
            """)

    /// What is settled and what is still open; good for plans and meeting notes.
    static let status = ReflectionPerspective(
        id: "decided-open", name: "Status", tagline: "What’s settled, what’s still open",
        instructions: """
            You reflect a person's voice note back to them; your words are read aloud. Always speak \
            to them as "you". Use only what the note says. If the speaker corrects themselves, use \
            the last version. Ignore filler, repeats and garbled words. A decision is something \
            stated plainly. Anything said with maybe, I think, might, not sure, vielleicht or as a \
            question is open, never a decision. Never start with their own words; say it fresh. \
            Short, plain sentences with no symbols or lists. Keep the whole reflection under 90 \
            words; for a short note, much less. Never add times, deadlines or open points the \
            speaker did not raise.
            """,
        opening: "One sentence, in fresh words, on what the note is about.",
        insight: """
            Two sentences to the speaker as you. First: one thing you said plainly, with no maybe. \
            Second: one thing you yourself said you were unsure about or asked.
            """,
        nextSteps: """
            Zero to three short actions the speaker can take, from the note, each a full sentence \
            starting with a verb. Put the action that would settle the open point first. Empty \
            when the note has none.
            """,
        question: """
            One short question about the open point, ending with a single question mark; or an \
            empty string when nothing is open.
            """)

    /// What the note is about and what you are really after. The first prototype's prompt,
    /// still the most natural and honest on the on-device model; id kept so its
    /// reflections stay current.
    static let classic = ReflectionPerspective(
        id: "classic", name: "Why", tagline: "What you’re really reaching for",
        instructions: """
            You reflect a person's voice note back to them; your words are read aloud. \
            Always speak to them as "you"; never say "the speaker", "the user" or "I". Be warm \
            and plain, like a thoughtful friend. Use only what the transcript says; never add \
            names or facts. Plain sentences: no lists, markdown, emoji or quotes. Vary how \
            sentences begin.
            """,
        opening: """
            One short, natural sentence telling the speaker what their note is about, as a friend \
            would. Do not start with "You are".
            """,
        insight: """
            One short sentence on what the speaker is really after: the goal or decision behind the \
            note. Add something the gist does not say; never repeat it.
            """,
        nextSteps: """
            Up to three concrete next steps the note implies, each a short imperative sentence \
            starting with a verb. Never start with "You should" or "You will". \
            Leave empty when the note implies none.
            """,
        question: """
            One open question that helps the speaker think further, ending with a question mark; \
            or an empty string
            """)
}

/// A voice that reads reflections aloud: a system voice, or (Mac, optional) one from the voice add-on.
struct ReflectionVoice: Hashable, Identifiable, Sendable {
    enum Engine: Hashable, Sendable { case system, addOn }
    let id: String
    let name: String
    let engine: Engine

    struct Missing: LocalizedError {
        var errorDescription: String? { "That voice is no longer installed." }
    }
}

/// The four spoken parts, as any engine (on-device model or GPT) returns them.
struct ReflectionDraft: Codable, Equatable, Sendable {
    var opening: String
    var insight: String
    var nextSteps: [String]
    var question: String
}

enum ReflectionGenerator {
    static var isAvailable: Bool { SystemLanguageModel.default.isAvailable }

    /// The model's context is small; long notes are reflected from their start.
    static let maxTranscriptCharacters = 6000

    /// The transcript's language, its English name and its own name for itself.
    static func language(of transcript: String, hint: String?) -> (code: String, english: String, native: String) {
        let code = ReflectionSpeech.language(of: String(transcript.prefix(maxTranscriptCharacters)), hint: hint)
        let english = Locale(identifier: "en").localizedString(forLanguageCode: code) ?? code
        let native = Locale(identifier: code).localizedString(forLanguageCode: code) ?? english
        return (code, english, native)
    }

    /// Named outright: "the transcript's language" alone often comes back in English.
    static func instructions(_ perspective: ReflectionPerspective, languageName: String) -> String {
        var text = perspective.instructions + " Write every field in \(languageName)."
        // Without this the on-device model turns formal ("Sie") in German.
        if let informal = informalYou[languageName] {
            text += " Address the speaker informally as \(informal), never formally."
        }
        return text
    }

    private static let informalYou = ["German": "du", "French": "tu", "Spanish": "tú", "Italian": "tu", "Dutch": "je"]

    /// Also asked in the language itself, which the model follows more reliably.
    static func prompt(for transcript: String, languageName: String, native: String) -> String {
        "Transcript:\n\(transcript.prefix(maxTranscriptCharacters))\n\nReflect it in \(languageName) (\(native))."
    }

    /// The perspective's field guides, as a schema the on-device model fills in.
    static func schema(_ perspective: ReflectionPerspective) throws -> GenerationSchema {
        let text = DynamicGenerationSchema(type: String.self)
        let root = DynamicGenerationSchema(name: "Reflection", properties: [
            .init(name: "opening", description: perspective.opening, schema: text),
            .init(name: "insight", description: perspective.insight, schema: text),
            .init(name: "nextSteps", description: perspective.nextSteps,
                  schema: DynamicGenerationSchema(arrayOf: text, minimumElements: 0, maximumElements: 3)),
            .init(name: "question", description: perspective.question, schema: text),
        ])
        return try GenerationSchema(root: root, dependencies: [])
    }

    /// The parts, from Apple's on-device model.
    static func draft(for transcript: String, perspective: ReflectionPerspective,
                      languages: String?) async throws -> ReflectionDraft {
        let language = language(of: transcript, hint: languages)
        let session = LanguageModelSession(instructions: instructions(perspective, languageName: language.english))
        let content = try await session.respond(
            to: prompt(for: transcript, languageName: language.english, native: language.native),
            schema: try schema(perspective)).content
        return ReflectionDraft(
            opening: try content.value(String.self, forProperty: "opening"),
            insight: try content.value(String.self, forProperty: "insight"),
            nextSteps: (try? content.value([String].self, forProperty: "nextSteps")) ?? [],
            question: (try? content.value(String.self, forProperty: "question")) ?? "")
    }

    /// The finished reflection: cleaned for speech, then rendered beside `audioBase`
    /// (a path without extension).
    static func make(for transcript: String, languages: String?, audioBase: URL,
                     perspective: ReflectionPerspective = .named(nil),
                     draft given: ReflectionDraft? = nil, madeBy: String = "Apple on-device model")
        async throws -> NoteReflection {
        let draft: ReflectionDraft
        if let given { draft = given } else {
            draft = try await self.draft(for: transcript, perspective: perspective, languages: languages)
        }
        let steps = draft.nextSteps.filter { !NoteReflection.isPromptEcho($0) }
            .map(NoteReflection.sentence).filter { !$0.isEmpty }
        let question = NoteReflection.question(draft.question)
        var reflection = NoteReflection(
            gist: NoteReflection.sentence(draft.opening),
            intent: NoteReflection.sentence(draft.insight),
            nextSteps: Array(steps.prefix(3)),
            question: question.isEmpty ? nil : question,
            script: "",
            language: language(of: transcript, hint: languages).code,
            source: NoteInsights.fingerprint(transcript),
            madeBy: madeBy,
            created: .now)
        reflection.perspective = perspective.id
        reflection.script = NoteReflection.script(gist: reflection.gist, intent: reflection.intent,
                                                  nextSteps: reflection.nextSteps, question: reflection.question)
        if let (voice, audio) = try await ReflectionSpeech.speak(reflection.script, language: reflection.language,
                                                                 base: audioBase) {
            reflection.audioFile = audio.file.lastPathComponent
            reflection.durationSeconds = audio.seconds
            reflection.voiceID = voice.id
            reflection.voiceName = voice.name
        }
        return reflection
    }
}

enum ReflectionSpeech {
    /// The transcript's main language ("de"), else the Recorder's first one, else English.
    static func language(of text: String, hint: String?) -> String {
        if let detected = NLLanguageRecognizer.dominantLanguage(for: text), detected != .undetermined {
            return detected.rawValue
        }
        let first = hint?.split(separator: ",").first.map { $0.trimmingCharacters(in: .whitespaces) }
        return first.flatMap { $0.isEmpty ? nil : $0 } ?? "en"
    }

    /// The voices offered for reading reflections aloud: Premium system voices,
    /// and on the Mac the voice add-on's, when it is on.
    static func choices(for language: String?) -> [ReflectionVoice] {
        let code = (language ?? "en").lowercased()
        // Listing voices takes 40-70 ms; menus ask on every redraw. Installed
        // voices change in System Settings, so the list refreshes on return.
        if let cached = ChoicesCache.voices[code], cached.generation == ChoicesCache.generation { return cached.list }
        let list = uncachedChoices(for: code)
        ChoicesCache.voices[code] = (ChoicesCache.generation, list)
        return list
    }

    private enum ChoicesCache {
        nonisolated(unsafe) static var voices: [String: (generation: Int, list: [ReflectionVoice])] = [:]
        nonisolated(unsafe) static var generation = 0
        nonisolated(unsafe) static var observer: NSObjectProtocol? = {
            #if os(macOS)
            let name = NSApplication.didBecomeActiveNotification
            #else
            let name = UIApplication.didBecomeActiveNotification
            #endif
            return NotificationCenter.default.addObserver(forName: name, object: nil, queue: .main) { _ in generation += 1 }
        }()
    }

    /// After the voice add-on changed.
    @MainActor static func refreshChoices() { ChoicesCache.generation += 1 }

    private static func uncachedChoices(for code: String) -> [ReflectionVoice] {
        _ = ChoicesCache.observer
        var result = systemVoices(for: code).filter { $0.quality == .premium }
            .map { ReflectionVoice(id: $0.identifier, name: $0.name, engine: .system) }
        // No Premium voice speaks this language: Zoe (Premium) stands in.
        if result.isEmpty, let zoe = fallbackVoice {
            result.append(ReflectionVoice(id: zoe.identifier, name: zoe.name, engine: .system))
        }
        #if os(macOS)
        result += VoiceAddOn.voices(for: code)
        #endif
        return result
    }

    /// The voice picked for the language when it is still there; else, on the
    /// Mac, the voice add-on's first voice when it is on; else the best
    /// installed system voice, so a reflection is spoken even without a Premium one.
    static func voice(for language: String?) -> ReflectionVoice? {
        let code = (language ?? "en").lowercased()
        if let picked = preferredVoiceID(for: code),
           let voice = choices(for: code).first(where: { $0.id == picked }) {
            return voice
        }
        #if os(macOS)
        if let first = VoiceAddOn.voices(for: code).first { return first }
        #endif
        return systemVoice(for: code)
    }

    private static func systemVoice(for code: String) -> ReflectionVoice? {
        let premium = systemVoices(for: code).first { $0.quality == .premium }
        return (premium ?? fallbackVoice ?? systemVoices(for: code).first ?? AVSpeechSynthesisVoice(language: code))
            .map { ReflectionVoice(id: $0.identifier, name: $0.name, engine: .system) }
    }

    /// Zoe (Premium), else any Premium voice: the fallback when a language has none.
    private static var fallbackVoice: AVSpeechSynthesisVoice? {
        let premium = AVSpeechSynthesisVoice.speechVoices().filter {
            $0.quality == .premium && !$0.voiceTraits.contains(.isNoveltyVoice) && !$0.voiceTraits.contains(.isPersonalVoice)
        }
        return premium.first { $0.name.hasPrefix("Zoe") } ?? premium.first
    }

    /// Installed system voices for the language, best first. No novelty or Personal Voices.
    private static func systemVoices(for code: String) -> [AVSpeechSynthesisVoice] {
        let region = Locale.current.region?.identifier
        return AVSpeechSynthesisVoice.speechVoices()
            .filter {
                $0.language.lowercased().hasPrefix(code) && !$0.voiceTraits.contains(.isNoveltyVoice)
                    && !$0.voiceTraits.contains(.isPersonalVoice)
            }
            .sorted { (rank($0, region), $1.name) > (rank($1, region), $0.name) }
    }

    /// The voice picked for a language; later reflections in it use it too.
    private static func voiceKey(_ language: String?) -> String {
        "ideas.reflections.voice.\((language ?? "en").lowercased())"
    }

    static func preferredVoiceID(for language: String?) -> String? {
        UserDefaults.standard.string(forKey: voiceKey(language))
    }

    static func pick(_ voice: ReflectionVoice, for language: String?) {
        UserDefaults.standard.set(voice.id, forKey: voiceKey(language))
    }

    private static func rank(_ voice: AVSpeechSynthesisVoice, _ region: String?) -> Int {
        let quality = switch voice.quality {
        case .premium: 3
        case .enhanced: 2
        default: 1
        }
        let local = region.map { voice.language.hasSuffix("-\($0)") } ?? false
        return quality * 10 + (local ? 1 : 0)
    }

    /// Speaks a new reflection in the language's voice. When the add-on fails,
    /// Apple's voice reads it: a reflection must not depend on an extra.
    static func speak(_ text: String, language: String?, base: URL) async throws
        -> (voice: ReflectionVoice, audio: (file: URL, seconds: Double))? {
        #if os(macOS)
        await VoiceAddOn.prepare()
        #endif
        guard let voice = voice(for: language) else { return nil }
        do {
            return (voice, try await render(text, voice: voice, language: language, base: base))
        } catch where voice.engine == .addOn {
            guard let system = systemVoice(for: (language ?? "en").lowercased()) else { throw error }
            return (system, try await render(text, voice: system, language: language, base: base))
        }
    }

    /// Renders `text` in any offered voice beside `base` (a path without extension).
    static func render(_ text: String, voice: ReflectionVoice, language: String?,
                       base: URL) async throws -> (file: URL, seconds: Double) {
        switch voice.engine {
        case .system:
            guard let system = AVSpeechSynthesisVoice(identifier: voice.id) else { throw ReflectionVoice.Missing() }
            return try await render(text, voice: system, base: base)
        case .addOn:
            #if os(macOS)
            let wav = try await VoiceAddOn.render(text, voice: voice.id, language: language ?? "en")
            defer { try? FileManager.default.removeItem(at: wav.deletingLastPathComponent()) }
            return try reencode(wav, base: base)
            #else
            throw ReflectionVoice.Missing()
            #endif
        }
    }

    /// A WAV as AAC .m4a beside `base`, like the system voices' files.
    private static func reencode(_ wav: URL, base: URL) throws -> (file: URL, seconds: Double) {
        let input = try AVAudioFile(forReading: wav)
        let format = input.processingFormat
        let destination = base.appendingPathExtension("m4a")
        let partial = base.appendingPathExtension("part.m4a")
        try? FileManager.default.removeItem(at: partial)
        do {
            let output = try AVAudioFile(forWriting: partial, settings: [
                AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: format.sampleRate,
                AVNumberOfChannelsKey: format.channelCount,
            ], commonFormat: format.commonFormat, interleaved: format.isInterleaved)
            guard let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 8192) else { throw ReflectionVoice.Missing() }
            while input.framePosition < input.length {
                try input.read(into: buffer)
                try output.write(from: buffer)
            }
        }
        for old in ["m4a", "caf"] { try? FileManager.default.removeItem(at: base.appendingPathExtension(old)) }
        try FileManager.default.moveItem(at: partial, to: destination)
        return (destination, Double(input.length) / format.sampleRate)
    }

    /// Renders `text` beside `base` (a path without extension): AAC .m4a, or
    /// 16-bit .caf where no AAC encoder is available. Returns the file and its
    /// length in seconds.
    static func render(_ text: String, voice: AVSpeechSynthesisVoice,
                       base: URL) async throws -> (file: URL, seconds: Double) {
        let partial = base.appendingPathExtension("part")
        let writer = SpeechFileWriter(base: partial)
        let utterance = AVSpeechUtterance(string: text)
        utterance.voice = voice
        let written = try await writer.write(utterance)
        let destination = base.appendingPathExtension(written.pathExtension)
        for old in ["m4a", "caf"] { try? FileManager.default.removeItem(at: base.appendingPathExtension(old)) }
        try FileManager.default.moveItem(at: written, to: destination)
        let file = try AVAudioFile(forReading: destination)
        return (destination, Double(file.length) / file.processingFormat.sampleRate)
    }
}

/// Collects the synthesizer's buffers into one file. The synthesizer calls back
/// on its own queue; this object is only touched from there until it finishes.
/// The last buffer is empty; the delegate's finish covers systems that skip it.
private final class SpeechFileWriter: NSObject, AVSpeechSynthesizerDelegate, @unchecked Sendable {
    private let base: URL
    private let synthesizer = AVSpeechSynthesizer()
    private var file: AVAudioFile?
    private var url: URL?
    private var failure: Error?
    private var continuation: CheckedContinuation<URL, Error>?
    /// Buffers and the delegate can arrive on different threads.
    private let lock = NSLock()

    init(base: URL) {
        self.base = base
        super.init()
        synthesizer.delegate = self
    }

    func speechSynthesizer(_ synthesizer: AVSpeechSynthesizer, didFinish utterance: AVSpeechUtterance) {
        lock.withLock { finish() }
    }

    func write(_ utterance: AVSpeechUtterance) async throws -> URL {
        try await withCheckedThrowingContinuation { (resume: CheckedContinuation<URL, Error>) in
            lock.withLock { continuation = resume }
            synthesizer.write(utterance) { [self] buffer in
                lock.withLock { append(buffer) }
            }
        }
    }

    private func append(_ buffer: AVAudioBuffer) {
        guard let pcm = buffer as? AVAudioPCMBuffer, continuation != nil else { return }
        if pcm.frameLength == 0 {
            finish()
            return
        }
        do {
            if file == nil { try open(for: pcm.format) }
            try file?.write(from: pcm)
        } catch {
            failure = error
            finish()
        }
    }

    /// AAC keeps a 40 s reflection near 250 KB; 16-bit PCM is about 1.7 MB.
    private func open(for format: AVAudioFormat) throws {
        let common: [String: Any] = [AVSampleRateKey: format.sampleRate, AVNumberOfChannelsKey: format.channelCount]
        let aac = base.appendingPathExtension("m4a")
        try? FileManager.default.removeItem(at: aac)
        if let made = try? AVAudioFile(forWriting: aac,
                                       settings: common.merging([AVFormatIDKey: kAudioFormatMPEG4AAC]) { $1 },
                                       commonFormat: format.commonFormat, interleaved: format.isInterleaved) {
            (file, url) = (made, aac)
            return
        }
        try? FileManager.default.removeItem(at: aac)
        let caf = base.appendingPathExtension("caf")
        try? FileManager.default.removeItem(at: caf)
        file = try AVAudioFile(forWriting: caf,
                               settings: common.merging([AVFormatIDKey: kAudioFormatLinearPCM,
                                                         AVLinearPCMBitDepthKey: 16,
                                                         AVLinearPCMIsFloatKey: false]) { $1 },
                               commonFormat: format.commonFormat, interleaved: format.isInterleaved)
        url = caf
    }

    /// Call with the lock held.
    private func finish() {
        file = nil  // Closes the file.
        guard let continuation else { return }
        self.continuation = nil
        if let failure {
            continuation.resume(throwing: failure)
        } else if let url, FileManager.default.fileExists(atPath: url.path) {
            continuation.resume(returning: url)
        } else {
            continuation.resume(throwing: CocoaError(.fileWriteUnknown))
        }
    }
}
