import Foundation

/// A Recorder this device has met, with everything Ideas knows about it.
struct KnownRecorder: Codable, Identifiable, Equatable, Sendable {
    /// The name it announces over Bluetooth and Bonjour and answers in `/api/device`,
    /// "Ideas Recorder 7K2M". Its random ending makes it the Recorder's identity.
    let id: String
    /// The name given here. It stays on this device: the announced one can be read by
    /// anyone nearby, and changing it would make the Recorder a stranger to other devices.
    var alias: String?
    /// Its details as last read; kept so they show while it sleeps.
    var device: RecorderDevice?
    var deviceRead: Date?
    var lastSynced: Date?
    /// Where it last answered on Wi‑Fi. Another Recorder may have the address by now,
    /// so whoever answers is always asked for its name first.
    var address: String?

    var name: String { alias ?? id }
}

/// All known Recorders. Their notes stay apart: see `LibraryNote.belongs`.
struct RecorderBook: Codable, Equatable, Sendable {
    private(set) var recorders: [KnownRecorder] = []
    /// Whose the notes and screenshots are that were saved before Ideas kept track:
    /// the one Recorder it knew then.
    private(set) var legacyOwner: String?

    static let earlier = "Earlier Recorder"

    subscript(id: String) -> KnownRecorder? { recorders.first { $0.id == id } }

    func name(of id: String) -> String { self[id]?.name ?? id }

    mutating func update(_ id: String, _ change: (inout KnownRecorder) -> Void) {
        if let index = recorders.firstIndex(where: { $0.id == id }) {
            change(&recorders[index])
        } else {
            var new = KnownRecorder(id: id)
            change(&new)
            recorders.append(new)
        }
    }

    enum RenameProblem: LocalizedError {
        case taken(String)
        var errorDescription: String? {
            switch self { case .taken(let name): "Another Recorder is already called “\(name)”." }
        }
    }

    /// An empty name, or the announced one, goes back to the announced name.
    mutating func rename(_ id: String, to input: String) throws {
        let name = String(input.split(whereSeparator: \.isWhitespace).joined(separator: " ").prefix(40))
        let alias = name.isEmpty || name == id ? nil : name
        if let alias, recorders.contains(where: {
            $0.id != id && ($0.name.caseInsensitiveCompare(alias) == .orderedSame || $0.id.caseInsensitiveCompare(alias) == .orderedSame)
        }) { throw RenameProblem.taken(alias) }
        update(id) { $0.alias = alias }
    }

    // MARK: On disk

    static func file(in folder: URL) -> URL { folder.appending(component: "recorders.json") }

    func save(in folder: URL) throws {
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try JSONEncoder().encode(self).write(to: Self.file(in: folder), options: .atomic)
    }

    /// The saved book; else a first one, from what the version for a single Recorder kept.
    /// `device` is the Recorder read last over Wi‑Fi: the notes marked as on the Recorder came with it.
    static func load(in folder: URL, hasNotes: Bool, device: RecorderDevice?, deviceRead: Date?) throws -> RecorderBook {
        do {
            return try JSONDecoder().decode(RecorderBook.self, from: Data(contentsOf: file(in: folder)))
        } catch CocoaError.fileReadNoSuchFile {
            var book = RecorderBook()
            if let device {
                book.update(device.name) { $0.device = device; $0.deviceRead = deviceRead; $0.lastSynced = deviceRead }
                book.legacyOwner = device.name
            } else if hasNotes {
                book.update(earlier) { _ in }
                book.legacyOwner = earlier
            }
            return book
        }
    }

    /// Before the first change by this version: a copy of the note list as it was.
    static func backUpLibrary(in folder: URL) throws {
        let copy = folder.appending(component: "library-before-several-recorders.json")
        let library = folder.appending(component: "library.json")
        guard !FileManager.default.fileExists(atPath: copy.path),
              FileManager.default.fileExists(atPath: library.path) else { return }
        try FileManager.default.copyItem(at: library, to: copy)
    }
}

extension LibraryNote {
    /// The Recorder it came from. Numbers and even dates repeat between Recorders,
    /// so nothing may be matched, deleted or downloaded without asking this first.
    func owner(legacy: String?) -> String? { recorder ?? legacy }

    func belongs(to id: String, legacy: String?) -> Bool { owner(legacy: legacy) == id }
}

extension [LibraryNote] {
    /// The saved note for one a Recorder lists. Its own notes come first. A note from before
    /// Ideas kept track is also its own if number and time to the second are the same.
    func match(number: Int, created: String, on id: String, legacy: String?) -> LibraryNote? {
        first { $0.number == number && $0.createdUTC == created && $0.belongs(to: id, legacy: legacy) }
            ?? (created.isEmpty ? nil : first { $0.recorder == nil && $0.number == number && $0.createdUTC == created })
    }
}

/// Which Recorder to sync next. One at a time: transfers share the radio, and each
/// Recorder gets its turn even while another one has much to send.
struct SyncSchedule {
    struct Target: Equatable {
        let recorder: String
        let address: String
        /// A deletion waits, and the paired link that may carry it is up.
        var canDelete = false
    }
    private struct Turn {
        let address: String
        var last: Date?
        var couldDelete = false
    }
    private var turns: [String: Turn] = [:]

    static let interval: TimeInterval = 60

    /// The Recorder waiting longest, or nil. The one returned counts as synced now.
    mutating func next(_ targets: [Target], now: Date = .now) -> Target? {
        turns = turns.filter { id, _ in targets.contains { $0.recorder == id } }
        for target in targets where turns[target.recorder]?.address != target.address {
            turns[target.recorder] = Turn(address: target.address)
        }
        // All deleted: the next deletion may go at once again.
        for target in targets where !target.canDelete { turns[target.recorder]?.couldDelete = false }
        let due = targets.filter { target in
            guard let turn = turns[target.recorder] else { return false }
            guard let last = turn.last else { return true }
            return now.timeIntervalSince(last) >= Self.interval || (target.canDelete && !turn.couldDelete)
        }
        guard let chosen = due.min(by: {
            (turns[$0.recorder]?.last ?? .distantPast) < (turns[$1.recorder]?.last ?? .distantPast)
        }) else { return nil }
        turns[chosen.recorder]?.last = now
        turns[chosen.recorder]?.couldDelete = chosen.canDelete
        return chosen
    }

    /// The minute counts from the end of a sync, however long it took.
    mutating func finished(_ id: String, now: Date = .now) { turns[id]?.last = now }
}
