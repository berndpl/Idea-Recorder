#if os(macOS)
import Foundation
import Synchronization

/// More voices for reading reflections aloud, from any speech program on this
/// Mac. Off unless a script is installed and Settings › Reflections turns it on;
/// Ideas needs neither to build nor to read reflections in Apple's voices.
///
/// Why a script and not a linked package: a package would have to be present to
/// build the project, would bring its models and libraries to everybody, and
/// would need sandbox exceptions for its files. macOS lets a sandboxed app run
/// scripts its user puts in `~/Library/Application Scripts/<bundle id>/`, and
/// only those; the app itself can't write there. The cost: a speech program that
/// starts for each reflection loads its model each time (seconds, not instant).
///
/// The script is named `voices`. See AddOns/README.md:
///     voices list               prints [{"id":"…","name":"…","languages":["en"]}, …]
///     voices speak ID LANGUAGE  reads the text on stdin, writes a WAV to stdout
enum VoiceAddOn {
    private struct Voice: Decodable, Sendable {
        var id: String
        var name: String
        var languages: [String]
    }

    enum Failure: LocalizedError {
        case notInstalled, noAudio, timedOut
        var errorDescription: String? {
            switch self {
            case .notInstalled: "No voice add-on is installed."
            case .noAudio: "The voice add-on returned no audio."
            case .timedOut: "The voice add-on took too long."
            }
        }
    }

    static let enabledKey = "ideas.reflections.voiceAddOn"
    static var isEnabled: Bool { UserDefaults.standard.bool(forKey: enabledKey) }

    /// The one folder a sandboxed app may run scripts from. Made by macOS.
    static var folder: URL? {
        try? FileManager.default.url(for: .applicationScriptsDirectory, in: .userDomainMask,
                                     appropriateFor: nil, create: true)
    }

    private static var script: URL? {
        guard let file = folder?.appending(component: "voices"),
              FileManager.default.fileExists(atPath: file.path) else { return nil }
        return file
    }

    static var isInstalled: Bool { script != nil }

    /// The script's voices; nil until it was asked. Listing is a process start,
    /// so menus read this copy.
    private static let listed = Mutex<[Voice]?>(nil)

    /// In the script's order: the first one is the default for its language
    /// until another voice is picked.
    static func voices(for language: String) -> [ReflectionVoice] {
        guard isEnabled, let voices = listed.withLock({ $0 }) else { return [] }
        let code = Locale.Language(identifier: language).languageCode
        return voices.filter { $0.languages.contains { Locale.Language(identifier: $0).languageCode == code } }
            .map { ReflectionVoice(id: $0.id, name: $0.name, engine: .addOn) }
    }

    /// Asks the script for its voices again; returns how many it has.
    @discardableResult static func reload() async throws -> Int {
        listed.withLock { $0 = nil }
        let voices = try JSONDecoder().decode([Voice].self, from: await run(["list"], timeout: 20))
        listed.withLock { $0 = voices }
        await ReflectionSpeech.refreshChoices()
        return voices.count
    }

    /// Before a reflection is spoken: the voices, if they weren't read yet. A
    /// broken add-on is no error here; Apple's voices stand in.
    static func prepare() async {
        guard isEnabled, isInstalled, listed.withLock({ $0 == nil }) else { return }
        _ = try? await reload()
    }

    /// Speaks `text` into a WAV in a fresh temporary folder; the caller moves
    /// what it needs and removes the folder.
    static func render(_ text: String, voice: String, language: String) async throws -> URL {
        let wav = try await run(["speak", voice, language], input: Data(text.utf8), timeout: 180)
        guard wav.starts(with: Data("RIFF".utf8)) else { throw Failure.noAudio }
        let folder = FileManager.default.temporaryDirectory.appending(path: "ideas-voice-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let file = folder.appending(path: "audio.wav")
        try wav.write(to: file)
        return file
    }

    /// Runs the script and returns what it printed. macOS offers no way to stop
    /// a user script, so after `timeout` the app moves on without it.
    private static func run(_ arguments: [String], input: Data = Data(), timeout: Double) async throws -> Data {
        guard let script else { throw Failure.notInstalled }
        let task = try NSUserUnixTask(url: script)
        let stdin = Pipe(), stdout = Pipe()
        // A script that ends without reading its input must not end the app.
        _ = fcntl(stdin.fileHandleForWriting.fileDescriptor, F_SETNOSIGPIPE, 1)
        task.standardInput = stdin.fileHandleForReading
        task.standardOutput = stdout.fileHandleForWriting

        let reader = Task.detached { stdout.fileHandleForReading.readDataToEndOfFile() }
        Task.detached {
            try? stdin.fileHandleForWriting.write(contentsOf: input)
            try? stdin.fileHandleForWriting.close()
        }
        try await withCheckedThrowingContinuation { (resume: CheckedContinuation<Void, Error>) in
            let once = Once(resume)
            task.execute(withArguments: arguments) { error in
                // Our copy of the writing end, or the reader never sees the end.
                try? stdout.fileHandleForWriting.close()
                once.finish(error)
            }
            DispatchQueue.global().asyncAfter(deadline: .now() + timeout) { once.finish(Failure.timedOut) }
        }
        return await reader.value
    }

    /// Whichever comes first, the script or the clock, answers; the other is ignored.
    private final class Once: Sendable {
        private let waiting: Mutex<CheckedContinuation<Void, Error>?>
        init(_ resume: CheckedContinuation<Void, Error>) { waiting = Mutex(resume) }
        func finish(_ error: Error?) {
            let resume = waiting.withLock { value in
                defer { value = nil }
                return value
            }
            if let error { resume?.resume(throwing: error) } else { resume?.resume() }
        }
    }
}
#endif
