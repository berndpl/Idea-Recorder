import Foundation

// Runs reflection perspectives on real transcripts with the on-device model
// and/or GPT, for side-by-side evaluation. Text only (no speech).
// Usage: ReflectionLab <perspectives.json> <transcripts dir> <output dir> [local|gpt|both]
// GPT needs OPENAI_API_KEY in the environment.
@main struct ReflectionLab {
    struct Result: Codable {
        var perspective: String
        var note: String
        var engine: String
        var language: String
        var seconds: Double
        var words: Int
        var script: String
        var draft: ReflectionDraft?
        var error: String?
        var flags: [String]
    }

    static func main() async throws {
        let arguments = Array(CommandLine.arguments.dropFirst())
        guard arguments.count >= 3 else {
            fatalError("usage: ReflectionLab <perspectives.json> <transcripts dir> <output dir> [local|gpt|both]")
        }
        let perspectives = try JSONDecoder().decode([ReflectionPerspective].self,
                                                    from: Data(contentsOf: URL(filePath: arguments[0])))
        let folder = URL(filePath: arguments[1], directoryHint: .isDirectory)
        let output = URL(filePath: arguments[2], directoryHint: .isDirectory)
        let engines = arguments.count > 3 ? (arguments[3] == "both" ? ["local", "gpt"] : [arguments[3]]) : ["local"]
        try FileManager.default.createDirectory(at: output, withIntermediateDirectories: true)
        let notes = try FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)
            .filter { $0.pathExtension == "txt" }.sorted { $0.lastPathComponent < $1.lastPathComponent }
        if engines.contains("local"), !ReflectionGenerator.isAvailable {
            fatalError("Apple on-device model unavailable")
        }

        var results: [Result] = []
        for note in notes {
            let transcript = try String(contentsOf: note, encoding: .utf8)
            let name = note.deletingPathExtension().lastPathComponent
            let language = ReflectionGenerator.language(of: transcript, hint: nil)
            for perspective in perspectives {
                for engine in engines {
                    let clock = ContinuousClock(), start = clock.now
                    var result = Result(perspective: perspective.id, note: name, engine: engine,
                                        language: language.code, seconds: 0, words: 0, script: "", flags: [])
                    do {
                        let draft = engine == "gpt"
                            ? try await gptDraft(transcript, perspective: perspective)
                            : try await ReflectionGenerator.draft(for: transcript, perspective: perspective,
                                                                  languages: nil)
                        let question = NoteReflection.question(draft.question)
                        result.draft = draft
                        result.script = NoteReflection.script(
                            gist: draft.opening, intent: draft.insight,
                            nextSteps: Array(draft.nextSteps.filter { !NoteReflection.isPromptEcho($0) }.map(NoteReflection.sentence).prefix(3)),
                            question: question.isEmpty ? nil : question)
                        result.words = result.script.split(whereSeparator: \.isWhitespace).count
                        result.flags = flags(result.script, transcript: transcript, language: language.code)
                    } catch {
                        result.error = "\(error)"
                    }
                    result.seconds = (start.duration(to: clock.now) / .seconds(1))
                    print("\(name) · \(perspective.id) · \(engine): \(result.words) words, "
                          + String(format: "%.1f s", result.seconds)
                          + (result.error.map { " ERROR \($0)" } ?? "")
                          + (result.flags.isEmpty ? "" : " flags: \(result.flags.joined(separator: ", "))"))
                    results.append(result)
                }
            }
        }
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys, .withoutEscapingSlashes]
        try encoder.encode(results).write(to: output.appending(component: "results.json"))
        print("wrote \(results.count) results to \(output.path)")
    }

    /// Mechanical problems a listener would notice.
    static func flags(_ script: String, transcript: String, language: String) -> [String] {
        var found: [String] = []
        let words = script.split(whereSeparator: \.isWhitespace).count
        if words < 25 { found.append("short \(words)") }
        if words > 130 { found.append("long \(words)") }
        if script.range(of: #"\b(the speaker|the user|der Sprecher|die Sprecherin|der Nutzer)\b"#,
                        options: [.regularExpression, .caseInsensitive]) != nil { found.append("third person") }
        if script.range(of: #"\b(He|he|His|his|him|Er|Ihn|ihm|Sie planen|Sie wollen|Sie suchen|Nehmen Sie|Ihr|Ihre)\b"#,
                        options: .regularExpression) != nil { found.append("he/Sie") }
        if script.range(of: #"[*#`\[\]()"“”„]"#, options: .regularExpression) != nil { found.append("symbols") }
        if language == "de", script.range(of: #"\b(du|dein|deine|dich|dir)\b"#,
                                          options: [.regularExpression, .caseInsensitive]) == nil {
            found.append("not German du")
        }
        if language == "en", script.range(of: #"\b(du|dein|nicht|und)\b"#, options: .regularExpression) != nil {
            found.append("German in English")
        }
        // Numbers the transcript never mentions are invented.
        func numbers(_ text: String) -> [String] {
            let pattern = try! NSRegularExpression(pattern: #"\d+"#)
            return pattern.matches(in: text, range: NSRange(text.startIndex..., in: text))
                .compactMap { Range($0.range, in: text).map { String(text[$0]) } }
        }
        let digits = Set(numbers(transcript))
        let invented = numbers(script).filter { !digits.contains($0) }
        if !invented.isEmpty { found.append("new numbers \(invented.joined(separator: " "))") }
        return found
    }

    /// The same perspective through OpenAI's Responses API with a strict JSON schema.
    static func gptDraft(_ transcript: String, perspective: ReflectionPerspective) async throws -> ReflectionDraft {
        guard let key = ProcessInfo.processInfo.environment["OPENAI_API_KEY"], !key.isEmpty else {
            throw NSError(domain: "lab", code: 1, userInfo: [NSLocalizedDescriptionKey: "OPENAI_API_KEY missing"])
        }
        let language = ReflectionGenerator.language(of: transcript, hint: nil)
        func text(_ description: String) -> [String: Any] { ["type": "string", "description": description] }
        let schema: [String: Any] = [
            "type": "object", "additionalProperties": false,
            "required": ["opening", "insight", "nextSteps", "question"],
            "properties": [
                "opening": text(perspective.opening),
                "insight": text(perspective.insight),
                "nextSteps": ["type": "array", "maxItems": 3, "description": perspective.nextSteps,
                              "items": ["type": "string"]],
                "question": text(perspective.question),
            ],
        ]
        let body: [String: Any] = [
            "model": "gpt-5.4-mini",
            "instructions": ReflectionGenerator.instructions(perspective, languageName: language.english),
            "input": ReflectionGenerator.prompt(for: transcript, languageName: language.english,
                                                native: language.native),
            "text": ["format": ["type": "json_schema", "name": "reflection", "strict": true, "schema": schema]],
        ]
        var request = URLRequest(url: URL(string: "https://api.openai.com/v1/responses")!)
        request.httpMethod = "POST"
        request.timeoutInterval = 90
        request.setValue("Bearer \(key)", forHTTPHeaderField: "Authorization")
        request.setValue("application/json", forHTTPHeaderField: "Content-Type")
        request.httpBody = try JSONSerialization.data(withJSONObject: body)
        let (data, response) = try await URLSession.shared.data(for: request)
        guard (response as? HTTPURLResponse)?.statusCode == 200,
              let json = try JSONSerialization.jsonObject(with: data) as? [String: Any],
              let outputs = json["output"] as? [[String: Any]],
              let text = outputs.compactMap({ $0["content"] as? [[String: Any]] }).joined()
                  .first(where: { $0["type"] as? String == "output_text" })?["text"] as? String else {
            throw NSError(domain: "lab", code: 2, userInfo: [NSLocalizedDescriptionKey:
                String(data: data.prefix(400), encoding: .utf8) ?? "bad response"])
        }
        return try JSONDecoder().decode(ReflectionDraft.self, from: Data(text.utf8))
    }
}
