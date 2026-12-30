import Foundation

// Usage: LocalTranscriberSmoke <audio file> [language …]
@main struct LocalTranscriberSmoke {
    static func main() async throws {
        let args = CommandLine.arguments
        guard args.count >= 2 else { print("usage: <audio> [lang…]"); exit(2) }
        print("available:", LocalTranscriber.isAvailable)
        let started = Date.now
        guard let result = try await LocalTranscriber.transcribe(URL(fileURLWithPath: args[1]),
                                                                 languages: Array(args.dropFirst(2))) else {
            print("no speech"); return
        }
        print(String(format: "%@ · confidence %.2f · %.1f s", result.language, result.confidence,
                     Date.now.timeIntervalSince(started)))
        print(result.text)
    }
}
