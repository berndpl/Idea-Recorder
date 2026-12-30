import Foundation

/// Date and time zone for a Recorder, in the form its firmware expects
/// (specification 6.12, X-EXT-2). It has no time zone database, so it gets the
/// offset for now and for the next changes of the clock.
enum RecorderClock {
    /// The Recorder keeps no more; about four years where clocks change twice a year.
    static let mostOffsets = 8

    static func time(_ now: Date) -> Data {
        Data("time\n\(stamp(now))".utf8)
    }

    /// The zone's name, then one line per offset: from when it applies, and minutes east of UTC.
    static func zone(_ zone: TimeZone, from now: Date) -> Data {
        var lines = ["zone", zone.identifier]
        var from: Date? = now
        while let at = from, lines.count < 2 + mostOffsets {
            lines.append("\(stamp(at)) \(zone.secondsFromGMT(for: at) / 60)")
            from = zone.nextDaylightSavingTimeTransition(after: at)
        }
        return Data(lines.joined(separator: "\n").utf8)
    }

    /// Always UTC and whole seconds: the only spelling the Recorder accepts.
    private static func stamp(_ date: Date) -> String {
        date.formatted(.iso8601)
    }
}
