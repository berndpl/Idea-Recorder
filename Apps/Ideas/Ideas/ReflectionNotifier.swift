import Foundation
import UserNotifications
import os

extension Notification.Name {
    /// A reflection notification was clicked. userInfo: "note" (UUID string), "play" (Bool).
    static let reflectionAction = Notification.Name("IdeasReflectionAction")
    /// A suggested-action notification was clicked. userInfo: "note" (UUID string),
    /// "action" (NoteAction id, present only when its button was clicked).
    static let noteAction = Notification.Name("IdeasNoteAction")
}

/// Settings › Suggested Actions; on unless turned off.
enum ActionNotifySettings {
    static let notifyKey = "ideas.actions.notify"
    static var notify: Bool { UserDefaults.standard.object(forKey: notifyKey) as? Bool ?? true }
}

/// Settings › Reflections; both on unless turned off.
enum ReflectionSettings {
    static let automaticKey = "ideas.reflections.automatic"
    static let notifyKey = "ideas.reflections.notify"

    static var automatic: Bool { UserDefaults.standard.object(forKey: automaticKey) as? Bool ?? true }
    static var notify: Bool { UserDefaults.standard.object(forKey: notifyKey) as? Bool ?? true }
}

/// "Reflection ready" notifications with a Play action, and suggested-action
/// notifications whose button runs the note's primary action.
@MainActor final class ReflectionNotifier: NSObject, UNUserNotificationCenterDelegate {
    static let shared = ReflectionNotifier()
    nonisolated static let category = "reflection"
    nonisolated static let playAction = "play"
    nonisolated static let runAction = "run"
    /// Every category registered so far; the button title is the action's.
    private var categories: [String: UNNotificationCategory] = [:]

    nonisolated static let log = Logger(subsystem: "de.plontsch.ideas", category: "notify")

    /// Asks the first time; logs why nothing shows when notifications are off.
    private func allowed(_ center: UNUserNotificationCenter, for what: String) async -> Bool {
        do {
            let granted = try await center.requestAuthorization(options: [.alert, .sound])
            if !granted { Self.log.notice("not allowed: \(what, privacy: .public)") }
            else { Self.log.notice("posting \(what, privacy: .public)") }
            return granted
        } catch {
            Self.log.error("authorization failed for \(what, privacy: .public): \(error.localizedDescription, privacy: .public)")
            return false
        }
    }

    /// Whether notifications can show, for Settings.
    static func authorization() async -> UNAuthorizationStatus {
        await UNUserNotificationCenter.current().notificationSettings().authorizationStatus
    }

    /// Call at launch, so a click that launched the app is delivered.
    func activate() {
        let center = UNUserNotificationCenter.current()
        center.delegate = self
        let play = UNNotificationAction(identifier: Self.playAction, title: "Play", options: [])
        categories[Self.category] = UNNotificationCategory(identifier: Self.category, actions: [play], intentIdentifiers: [])
        center.setNotificationCategories(Set(categories.values))
    }

    /// "Add to Groceries" for a note a sync just brought in; its button runs it.
    func announce(_ action: NoteAction, for note: LibraryNote, detail: String) async {
        let center = UNUserNotificationCenter.current()
        guard await allowed(center, for: "action \(action.title) on #\(note.number)") else { return }
        let categoryID = "action-\(action.title)"
        if categories[categoryID] == nil {
            // Opening a chat or the map needs the app in front.
            let options: UNNotificationActionOptions = switch action.kind {
            case .chat, .map, .appleMaps: [.foreground]
            case .reminders, .copy: []
            }
            let run = UNNotificationAction(identifier: Self.runAction, title: action.title, options: options)
            categories[categoryID] = UNNotificationCategory(identifier: categoryID, actions: [run], intentIdentifiers: [])
            center.setNotificationCategories(Set(categories.values))
        }
        let content = UNMutableNotificationContent()
        content.title = action.title
        content.subtitle = note.insights?.title ?? note.title
        content.body = detail
        content.categoryIdentifier = categoryID
        content.userInfo = ["note": note.id.uuidString, "action": action.id]
        do {
            try await center.add(UNNotificationRequest(identifier: "action-\(note.id.uuidString)",
                                                       content: content, trigger: nil))
        } catch {
            Self.log.error("action post failed: \(error.localizedDescription, privacy: .public)")
        }
    }

    /// Asks for permission the first time.
    func announce(_ note: LibraryNote) async {
        guard let reflection = note.reflection else { return }
        let center = UNUserNotificationCenter.current()
        guard await allowed(center, for: "reflection on #\(note.number)") else { return }
        let content = UNMutableNotificationContent()
        content.title = "Reflection ready"
        content.subtitle = note.insights?.title ?? note.title
        content.body = reflection.gist
        content.categoryIdentifier = Self.category
        content.userInfo = ["note": note.id.uuidString]
        try? await center.add(UNNotificationRequest(identifier: "reflection-\(note.id.uuidString)",
                                                    content: content, trigger: nil))
    }

    nonisolated func userNotificationCenter(_ center: UNUserNotificationCenter,
                                            didReceive response: UNNotificationResponse) async {
        let info = response.notification.request.content.userInfo
        guard let id = info["note"] as? String else { return }
        if let action = info["action"] as? String {
            let run = response.actionIdentifier == Self.runAction
            await MainActor.run {
                NotificationCenter.default.post(name: .noteAction, object: nil,
                                                userInfo: run ? ["note": id, "action": action] : ["note": id])
            }
            return
        }
        let play = response.actionIdentifier == Self.playAction
        await MainActor.run {
            NotificationCenter.default.post(name: .reflectionAction, object: nil,
                                            userInfo: ["note": id, "play": play])
        }
    }

    nonisolated func userNotificationCenter(_ center: UNUserNotificationCenter,
                                            willPresent notification: UNNotification) async
        -> UNNotificationPresentationOptions {
        [.banner, .sound]
    }
}
