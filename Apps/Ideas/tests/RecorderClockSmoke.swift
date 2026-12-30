import Foundation

// Checks the time and time zone messages against the firmware's rules.
// Build with Ideas/RecorderClock.swift. With the argument "print" it writes the
// zone message for Berlin, for the firmware's own parser.
@main enum RecorderClockSmoke {
    static func main() {
        let now = Date(timeIntervalSince1970: 1_893_585_600)   // 2030-01-02 12:00 UTC
        func text(_ data: Data) -> String { String(decoding: data, as: UTF8.self) }
        let berlin = text(RecorderClock.zone(TimeZone(identifier: "Europe/Berlin")!, from: now))
        if CommandLine.arguments.contains("print") { return print(berlin, terminator: "") }

        precondition(text(RecorderClock.time(now)) == "time\n2030-01-02T12:00:00Z")
        precondition(text(RecorderClock.time(now.addingTimeInterval(0.7))) == "time\n2030-01-02T12:00:00Z")
        let lines = berlin.split(separator: "\n")
        precondition(Array(lines.prefix(5)) == ["zone", "Europe/Berlin", "2030-01-02T12:00:00Z 60",
                                                "2030-03-31T01:00:00Z 120", "2030-10-27T01:00:00Z 60"])
        precondition(lines.count == 10)
        // No changes of the clock, and an offset that is not a full hour.
        precondition(text(RecorderClock.zone(TimeZone(identifier: "Asia/Kolkata")!, from: now)) == "zone\nAsia/Kolkata\n2030-01-02T12:00:00Z 330")
        for id in TimeZone.knownTimeZoneIdentifiers {
            precondition(RecorderClock.zone(TimeZone(identifier: id)!, from: now).count <= 500, "\(id) is too long")
        }
        print("clock messages ok, \(TimeZone.knownTimeZoneIdentifiers.count) zones fit")
    }
}
