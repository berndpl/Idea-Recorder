import AVFoundation
import Foundation
import NaturalLanguage
import Speech

/// Transcribes a recording on this device with Apple's speech recognition,
/// for notes the Recorder couldn't transcribe (it had no internet). Works
/// offline once a language's model is installed; the first note in a
/// language downloads it. The Recorder's own transcript replaces this one
/// when a Wi‑Fi sync brings it.
enum LocalTranscriber {
    /// Stored as the note's model, so the info sheet says who transcribed it.
    static let modelName = "Apple Speech (on device)"

    struct Result: Sendable, Equatable {
        let text: String
        /// "de", as the Recorder reports languages.
        let language: String
        let confidence: Double
    }

    enum Failure: LocalizedError {
        case noLanguage
        var errorDescription: String? { "On-device transcription doesn’t support your languages." }
    }

    static var isAvailable: Bool { SpeechTranscriber.isAvailable }

    /// Transcribes in the two likeliest languages and keeps the one whose text
    /// reads as that language. A recognizer given speech in another language
    /// mostly writes that other language's words, so the text gives the wrong
    /// one away; the recognizer's own confidence barely differs (0.72 vs 0.74
    /// on an English note). Nil when nothing was said.
    static func transcribe(_ url: URL, languages: [String]) async throws -> Result? {
        let candidates = await locales(for: languages + Locale.preferredLanguages)
        guard !candidates.isEmpty else { throw Failure.noLanguage }
        var results: [Result] = []
        for locale in candidates.prefix(2) {
            if let result = try await transcribe(url, locale: locale) { results.append(result) }
        }
        return pick(results)
    }

    /// Prefers a transcript written in its own language, then the more confident one.
    static func pick(_ results: [Result]) -> Result? {
        results.max { a, b in
            let (aFits, bFits) = (reads(a.text, as: a.language), reads(b.text, as: b.language))
            return aFits != bFits ? bFits : a.confidence < b.confidence
        }
    }

    static func reads(_ text: String, as language: String) -> Bool {
        let recognizer = NLLanguageRecognizer()
        recognizer.processString(text)
        return recognizer.dominantLanguage?.rawValue == language
    }

    static func transcribe(_ url: URL, locale: Locale) async throws -> Result? {
        let transcriber = SpeechTranscriber(locale: locale, transcriptionOptions: [], reportingOptions: [],
                                            attributeOptions: [.transcriptionConfidence])
        if let install = try await AssetInventory.assetInstallationRequest(supporting: [transcriber]) {
            try await install.downloadAndInstall()
        }
        let file = try AVAudioFile(forReading: url)
        let collect = Task {
            var text = AttributedString()
            for try await result in transcriber.results where result.isFinal {
                if !text.characters.isEmpty { text += AttributedString(" ") }
                text += result.text
            }
            return text
        }
        let analyzer = SpeechAnalyzer(modules: [transcriber])
        do {
            if let end = try await analyzer.analyzeSequence(from: file) {
                try await analyzer.finalizeAndFinish(through: end)
            } else {
                await analyzer.cancelAndFinishNow()
            }
        } catch {
            collect.cancel()
            throw error
        }
        let text = try await collect.value
        let plain = String(text.characters).trimmingCharacters(in: .whitespacesAndNewlines)
        guard !plain.isEmpty else { return nil }
        return Result(text: plain, language: locale.language.languageCode?.identifier ?? locale.identifier,
                      confidence: confidence(of: text))
    }

    /// Mean word confidence, weighted by length.
    static func confidence(of text: AttributedString) -> Double {
        var weighted = 0.0, total = 0.0
        for run in text.runs {
            guard let value = run.transcriptionConfidence else { continue }
            let length = Double(text[run.range].characters.count)
            weighted += value * length
            total += length
        }
        return total > 0 ? weighted / total : 0
    }

    /// The supported locales for these language identifiers, in order, once each.
    private static func locales(for identifiers: [String]) async -> [Locale] {
        var found: [Locale] = []
        for identifier in identifiers {
            guard let locale = await SpeechTranscriber.supportedLocale(equivalentTo: Locale(identifier: identifier)),
                  !found.contains(where: { $0.language.languageCode == locale.language.languageCode })
            else { continue }
            found.append(locale)
        }
        return found
    }
}
