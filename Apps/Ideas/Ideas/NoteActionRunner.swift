import EventKit
import MapKit
import SwiftUI

/// Carries out a note's actions. Shared by the Mac and iOS: Reminders through
/// EventKit, places through MapKit, conversations through a URL.
@MainActor
enum NoteActionRunner {
    /// What an action did and where its result is, so it never happens out of sight.
    struct Outcome: Equatable, Sendable {
        /// "Added 5 to Groceries".
        var message: String
        /// What was copied, as a short preview.
        var detail: String? = nil
        /// Where the result lives, opened at once and offered again: the Reminders list.
        var target: URL? = nil
        var targetName: String? = nil
    }

    /// Runs `action` and says what it did. Chat, Apple Maps and the map sheet
    /// show their own result; `.map` is presented by the caller.
    static func run(_ action: NoteAction, classification: NoteClassification,
                    openURL: OpenURLAction) async throws -> Outcome? {
        switch action.kind {
        case .reminders(let list, let items):
            let (message, calendar) = try await addReminders(items, to: list)
            return Outcome(message: message, target: remindersURL(for: calendar), targetName: "Reminders")
        case .appleMaps:
            let items = await resolve(classification.places)
            guard !items.isEmpty else { throw ActionError.noPlacesFound }
            await openInMaps(items)
            return nil
        case .chat(let prompt):
            guard let url = NoteClassification.chatURL(prompt) else { return nil }
            openURL(url)
            return nil
        case .copy(let text):
            Platform.copy(text)
            let lines = text.split(whereSeparator: \.isNewline).filter { !$0.trimmingCharacters(in: .whitespaces).isEmpty }
            let preview = lines.prefix(3).joined(separator: "\n") + (lines.count > 3 ? "\n…" : "")
            return Outcome(message: lines.count > 1 ? "Copied \(lines.count) lines to the clipboard"
                                                    : "Copied to the clipboard",
                           detail: preview)
        case .map:
            return nil
        }
    }

    enum ActionError: LocalizedError {
        case remindersDenied, noReminderList, noPlacesFound

        var errorDescription: String? {
            switch self {
            case .remindersDenied:
                "Ideas can’t add reminders. Allow it in System Settings › Privacy & Security › Reminders."
            case .noReminderList:
                "No default Reminders list is available. Set a default list in Reminders."
            case .noPlacesFound:
                "None of the places could be found on the map."
            }
        }
    }

    private static let store = EKEventStore()

    static var canReadReminderLists: Bool {
        EKEventStore.authorizationStatus(for: .reminder) == .fullAccess
    }

    static func requestReminderAccess() async throws {
        guard try await store.requestFullAccessToReminders() else { throw ActionError.remindersDenied }
    }

    static func reminderDestinationName(for name: String?) -> String? {
        // A named destination is also the name used if the list needs creating.
        guard canReadReminderLists else { return name }
        return existingReminderList(named: name)?.title ?? name
    }

    /// The list in Reminders; the app opens on it (or at least opens) for this URL.
    static func remindersURL(for calendar: EKCalendar) -> URL? {
        URL(string: "x-apple-reminderkit://REMCDList/\(calendar.calendarIdentifier)")
    }

    /// Adds each item once: items already open in that list are skipped.
    static func addReminders(_ items: [String], to listName: String?) async throws -> (String, EKCalendar) {
        try await requestReminderAccess()
        let calendar = try reminderList(named: listName)
        let open = try await openReminders(in: calendar)
        var added = 0
        for title in items where !open.contains(title.lowercased()) {
            let reminder = EKReminder(eventStore: store)
            reminder.title = title
            reminder.calendar = calendar
            try store.save(reminder, commit: false)
            added += 1
        }
        try store.commit()
        let skipped = items.count - added
        return ("Added \(added) to \(calendar.title)" + (skipped > 0 ? " · \(skipped) already there" : ""), calendar)
    }

    private static func existingReminderList(named name: String?) -> EKCalendar? {
        if let name {
            return store.calendars(for: .reminder).first {
                $0.title.caseInsensitiveCompare(name) == .orderedSame
            }
        }
        return store.defaultCalendarForNewReminders()
    }

    private static func reminderList(named name: String?) throws -> EKCalendar {
        if let existing = existingReminderList(named: name) { return existing }
        guard let name, let fallback = existingReminderList(named: nil) else { throw ActionError.noReminderList }
        let list = EKCalendar(for: .reminder, eventStore: store)
        list.title = name
        list.source = fallback.source
        try store.saveCalendar(list, commit: true)
        return list
    }

    private static func openReminders(in calendar: EKCalendar) async throws -> Set<String> {
        let predicate = store.predicateForIncompleteReminders(withDueDateStarting: nil, ending: nil,
                                                              calendars: [calendar])
        return await titles(of: predicate, in: store)
    }

    /// EventKit calls back on its own queue, so the callback must not be
    /// main-actor isolated (Swift traps when it checks the executor there).
    private nonisolated static func titles(of predicate: NSPredicate, in store: EKEventStore) async -> Set<String> {
        await withCheckedContinuation { (continuation: CheckedContinuation<Set<String>, Never>) in
            store.fetchReminders(matching: predicate) { @Sendable reminders in
                continuation.resume(returning: Set((reminders ?? []).compactMap { $0.title?.lowercased() }))
            }
        }
    }

    /// Apple Maps with every stop; async on the Mac, immediate on iOS.
    static func openInMaps(_ places: [ResolvedPlace]) async {
        #if os(macOS)
        _ = await MKMapItem.openMaps(with: places.map(\.item))
        #else
        MKMapItem.openMaps(with: places.map(\.item))
        #endif
    }

    struct ResolvedPlace: Identifiable {
        let id: Int
        let place: NoteClassification.Place
        let item: MKMapItem
    }

    /// Finds each place on the map; places that can't be found are left out.
    static func resolve(_ places: [NoteClassification.Place]) async -> [ResolvedPlace] {
        var result: [ResolvedPlace] = []
        for (index, place) in places.enumerated() {
            let request = MKLocalSearch.Request()
            request.naturalLanguageQuery = place.query
            guard let item = try? await MKLocalSearch(request: request).start().mapItems.first else { continue }
            item.name = place.name
            result.append(ResolvedPlace(id: index, place: place, item: item))
        }
        return result
    }
}

/// A note's places as pins, in the order said, with Open in Maps.
struct PlacesMapView: View {
    let title: String
    let places: [NoteClassification.Place]
    @Environment(\.dismiss) private var dismiss
    @State private var resolved: [NoteActionRunner.ResolvedPlace] = []
    @State private var searching = true
    @State private var position: MapCameraPosition = .automatic

    var body: some View {
        NavigationStack {
            VStack(spacing: 0) {
                Map(position: $position) {
                    ForEach(resolved) { stop in
                        Marker("\(stop.id + 1). \(stop.place.name)", coordinate: stop.item.location.coordinate)
                    }
                }
                .overlay {
                    if searching { ProgressView() }
                }
                List {
                    ForEach(Array(places.enumerated()), id: \.offset) { index, place in
                        let found = resolved.contains { $0.id == index }
                        Label {
                            VStack(alignment: .leading, spacing: 2) {
                                Text(place.name)
                                Text(found || searching ? place.query : "Not found: \(place.query)")
                                    .font(.caption).foregroundStyle(.secondary)
                            }
                        } icon: {
                            Text("\(index + 1)").monospacedDigit().foregroundStyle(found ? .primary : .secondary)
                        }
                    }
                }
                .frame(maxHeight: 220)
            }
            .navigationTitle(title)
            .toolbar {
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") { dismiss() }
                }
                ToolbarItem {
                    Button("Open in Maps", systemImage: "arrow.up.forward.app") {
                        Task { await NoteActionRunner.openInMaps(resolved) }
                    }
                    .disabled(resolved.isEmpty)
                }
            }
        }
        #if os(macOS)
        .frame(minWidth: 560, minHeight: 520)
        #endif
        .task {
            resolved = await NoteActionRunner.resolve(places)
            searching = false
        }
    }
}
