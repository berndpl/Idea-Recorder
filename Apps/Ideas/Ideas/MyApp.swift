import UserNotifications
import SwiftUI
#if os(macOS)
import AppKit
#endif

/// The formatted transcript is the default; View > Show Plain Transcript
/// switches to the transcript as the Recorder shows it, until the next launch.
enum TranscriptPreference {
    static let plainKey = "ideas.showPlainTranscript"
}

@main struct MyApp: App {
    @AppStorage(TranscriptPreference.plainKey) private var showPlainTranscript = false

    init() {
        UserDefaults.standard.removeObject(forKey: TranscriptPreference.plainKey)
        ReflectionNotifier.shared.activate()
        #if os(macOS)
        Task { await VoiceAddOn.prepare() }
        #endif
    }

    var body: some Scene {
        #if os(macOS)
        Window("Ideas", id: "library") {
            ContentView()
                .frame(minWidth: 640, minHeight: 420)
                // The note's own title leads; the app's name in the toolbar adds nothing.
                .toolbar(removing: .title)
        }
        .defaultSize(width: 900, height: 600)
        .commands {
            CommandGroup(replacing: .appInfo) {
                Button("About Ideas") { BuildInfo.showAbout() }
            }
            CommandGroup(after: .newItem) {
                Button("Sync Now") { NotificationCenter.default.post(name: .syncNow, object: nil) }
                    .keyboardShortcut("r")
            }
            CommandGroup(before: .sidebar) {
                Toggle("Show Plain Transcript", isOn: $showPlainTranscript)
                    .keyboardShortcut("p", modifiers: [.command, .option])
                Divider()
            }
            SelfEditCommands()
        }
        Settings {
            IdeasSettings()
                .frame(width: 420)
                .fixedSize(horizontal: false, vertical: true)
        }
        #else
        WindowGroup {
            ContentView()
        }
        #endif
    }
}

/// Ideas › Settings (⌘,) on the Mac; the gear in the iOS toolbar.
struct IdeasSettings: View {
    @AppStorage(ReflectionSettings.automaticKey) private var automaticReflections = true
    @AppStorage(ReflectionSettings.notifyKey) private var notifyReflections = true
    @AppStorage(ReflectionPerspective.selectedKey) private var perspectiveID = ReflectionPerspective.all[0].id
    @AppStorage(ActionNotifySettings.notifyKey) private var notifyActions = true

    var body: some View {
        Form {
            Section {
                Toggle("Automatic Reflections", isOn: $automaticReflections)
                Toggle("Notify When Ready", isOn: $notifyReflections)
                    .disabled(!automaticReflections)
                Picker("Perspective", selection: $perspectiveID) {
                    ForEach(ReflectionPerspective.all) { perspective in
                        VStack(alignment: .leading) {
                            Text(perspective.name)
                            Text(perspective.tagline).font(.caption).foregroundStyle(.secondary)
                        }
                        .tag(perspective.id)
                    }
                }
                .pickerStyle(.inline)
            } header: {
                Text("Reflections")
            } footer: {
                Text("""
                    A short spoken take on each new note from the perspective you pick: Why (what you \
                    are really after), Stress Test (what the plan rests on and plan B) or Status (what \
                    is settled and what is open). The Recorder writes each new note’s reflection with its \
                    other insights, from the perspective picked here; notes it did not reflect are \
                    written on this \(ThisDevice.name) with Apple’s on-device model. Each is read aloud \
                    on this \(ThisDevice.name) in the voice you pick in the note’s Info: Premium \
                    voices (add them in System Settings › Accessibility › Spoken Content). Only notes \
                    from a live sync notify.
                    """)
                    .font(.caption).foregroundStyle(.secondary)
            }
            #if os(macOS)
            VoiceAddOnSection()
            #endif
            Section {
                Toggle("Notify for New Notes", isOn: $notifyActions)
                NotificationPermissionRow()
            } header: {
                Text("Suggested Actions")
            } footer: {
                Text("""
                    When a sync brings in a note with something to do (groceries, tasks, places, a text \
                    to write, a meeting to prepare), a notification offers its action, such as Add to \
                    Groceries, as a button. Only notes from a live sync notify.
                    """)
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
    }
}

#if os(macOS)
/// Voices from another speech program on this Mac: optional, and off until turned on.
private struct VoiceAddOnSection: View {
    @AppStorage(VoiceAddOn.enabledKey) private var enabled = false
    @State private var installed = VoiceAddOn.isInstalled
    @State private var status: String?
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        Section {
            Toggle("Use Voice Add-on", isOn: $enabled)
                .disabled(!installed && !enabled)
            LabeledContent(status ?? (installed ? "Installed" : "Not installed")) {
                Button("Show Folder") {
                    if let folder = VoiceAddOn.folder { NSWorkspace.shared.open(folder) }
                }
            }
        } header: {
            Text("Voice Add-on")
        } footer: {
            Text("""
                Optional: reads reflections in voices from another speech program on this Mac, through a \
                script named “voices” in this folder. AddOns/README.md in the project explains it. Without \
                it, Apple’s voices read.
                """)
                .font(.caption).foregroundStyle(.secondary)
        }
        .task(id: enabled) { await check() }
        // Back from Finder: the script may be there now.
        .onChange(of: scenePhase) { _, phase in if phase == .active { Task { await check() } } }
    }

    private func check() async {
        installed = VoiceAddOn.isInstalled
        guard enabled, installed else {
            status = nil
            ReflectionSpeech.refreshChoices()
            return
        }
        do {
            let count = try await VoiceAddOn.reload()
            status = count == 1 ? "1 voice" : "\(count) voices"
        } catch {
            status = "Doesn’t work: \(error.localizedDescription)"
        }
    }
}
#endif

/// Whether the system lets Ideas notify: allow it here, or open System Settings when it was turned off.
private struct NotificationPermissionRow: View {
    @State private var status: UNAuthorizationStatus?
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        LabeledContent("Notifications") {
            switch status {
            case .authorized, .provisional, .ephemeral:
                Text("Allowed").foregroundStyle(.secondary)
            case .notDetermined:
                Button("Allow…") {
                    Task {
                        _ = try? await UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound])
                        status = await ReflectionNotifier.authorization()
                    }
                }
            case .denied:
                Button("Turn On in System Settings…") { Platform.openNotificationSettings() }
            default:
                ProgressView().controlSize(.small)
            }
        }
        .task(id: scenePhase) { status = await ReflectionNotifier.authorization() }
    }
}

#if os(macOS)
private enum BuildInfo {
    @MainActor static func showAbout() {
        // Stamped into Info.plist by the "Stamp Build Date" build phase.
        let raw = Bundle.main.infoDictionary?["BuildDate"] as? String
        let date = raw.flatMap { try? Date($0, strategy: .iso8601) }
        let label = date.map { "Built \($0.formatted(date: .abbreviated, time: .shortened))" } ?? "Build date unavailable"
        NSApp.orderFrontStandardAboutPanel(options: [.credits: NSAttributedString(string: label)])
        NSApp.activate()
    }
}
#endif
