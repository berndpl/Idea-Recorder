import AVFoundation
import Foundation

// Makes reflections with the real on-device model and voices, and checks
// their structure (not the wording).
// Usage: ReflectionSmoke <output dir> [transcript.txt …]
@main struct ReflectionSmoke {
    static func main() async throws {
        let arguments = CommandLine.arguments.dropFirst()
        guard let output = arguments.first.map({ URL(filePath: $0, directoryHint: .isDirectory) }) else {
            fatalError("usage: ReflectionSmoke <output dir> [transcript.txt …]")
        }
        try FileManager.default.createDirectory(at: output, withIntermediateDirectories: true)

        // Script composition: markdown, list markers and emoji go; sentences end.
        let script = NoteReflection.script(gist: "**you** want a reflector", intent: "- decide on voices 🎙",
                                           nextSteps: ["1. sketch the flow", ""], question: nil)
        check(script == "You want a reflector. Decide on voices. Sketch the flow.", "script: \(script)")
        check(!NoteReflection.worthReflecting("Buy milk and eggs tomorrow"), "short note skipped")
        check(NoteReflection.question("what would you measure.") == "What would you measure?", "question mark")
        check(ReflectionSpeech.language(of: "Ich würde daraus einen niedrigen Hocker bauen, mit einem Rahmen.",
                                        hint: nil) == "de", "German detected")
        check(ReflectionSpeech.voice(for: "de")?.language.hasPrefix("de") == true, "German voice")

        // Speech needs no model: render a fixed script in English and German.
        for (language, text) in [("en", "You want a reflector. Decide on voices. Sketch the flow."),
                                 ("de", "Du willst einen Hocker bauen. Zeichne zuerst den Rahmen.")] {
            guard let voice = ReflectionSpeech.voice(for: language) else {
                check(false, "\(language): voice")
                continue
            }
            let (file, seconds) = try await ReflectionSpeech.render(
                text, voice: voice, base: output.appending(component: "speech-\(language)"))
            check(seconds > 2 && seconds < 20, "\(language): rendered \(seconds) s")
            let bytes = (try? file.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0
            print("speech-\(language): \(voice.name) (\(voice.language), quality \(voice.quality.rawValue)), "
                  + String(format: "%.1f s, ", seconds) + "\(file.lastPathComponent) \(bytes / 1024) KB")
        }

        guard ReflectionGenerator.isAvailable else {
            print("SKIP generation: Apple on-device model unavailable")
            return
        }
        var inputs: [(String, String)] = [("sample-en", """
            Okay, so I want to rethink how the morning standup works. Right now everyone just lists \
            what they did yesterday and nobody listens. I think we should switch to a written update \
            in the channel and only meet when someone is blocked. I need to talk to Sam about it first \
            and maybe try it for two weeks to see whether people actually like it.
            """)]
        for path in arguments.dropFirst() {
            inputs.append((URL(filePath: path).deletingPathExtension().lastPathComponent,
                           try String(contentsOfFile: path, encoding: .utf8)))
        }
        for (name, transcript) in inputs {
            guard NoteReflection.worthReflecting(transcript) else {
                print("\(name): skipped (short)")
                continue
            }
            let audioBase = output.appending(component: name)
            let clock = ContinuousClock()
            let start = clock.now
            let reflection = try await ReflectionGenerator.make(for: transcript, languages: nil, audioBase: audioBase)
            let words = reflection.script.split(whereSeparator: \.isWhitespace).count
            check(!reflection.gist.isEmpty, "\(name): gist")
            check(reflection.nextSteps.count <= 3, "\(name): ≤ 3 steps")
            check(reflection.script.range(of: #"[*#`]|^\s*[-•]"#, options: .regularExpression) == nil,
                  "\(name): no markdown")
            check(reflection.source == NoteInsights.fingerprint(transcript), "\(name): fingerprint")
            check(reflection.question?.hasSuffix("?") ?? true, "\(name): question ends with ?")
            check(reflection.language != "de" || reflection.script.range(of: #"\b(du|dein|deine|dich|dir)\b"#,
                options: [.regularExpression, .caseInsensitive]) != nil, "\(name): German reflection")
            check((reflection.durationSeconds ?? 0) > 3, "\(name): audio length")
            check(reflection.audioFile.map {
                FileManager.default.fileExists(atPath: output.appending(component: $0).path)
            } == true, "\(name): audio file")
            print("""
                \(name) [\(reflection.language ?? "?"), \(reflection.voiceName ?? "no voice"), \
                \(words) words, \(String(format: "%.1f", reflection.durationSeconds ?? 0)) s audio, \
                made in \(start.duration(to: clock.now).formatted(.units(allowed: [.seconds])))]
                  \(reflection.script)
                """)
        }
        print(failures == 0 ? "ReflectionSmoke passed" : "ReflectionSmoke: \(failures) failed")
        if failures > 0 { exit(1) }
    }

    nonisolated(unsafe) static var failures = 0
    static func check(_ condition: Bool, _ label: String) {
        if !condition {
            failures += 1
            print("FAIL \(label)")
        }
    }
}
