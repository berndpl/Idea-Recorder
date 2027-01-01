import AVFoundation
import SwiftUI

/// What tapping the Recorder in the sidebar shows: storage, Wi‑Fi and its screenshots.
struct RecorderDetailView: View {
    let name: String
    /// What the Recorder itself shows and announces; differs once it has been renamed.
    let announcedName: String
    /// Gets the name as typed; empty means the announced name.
    let rename: (String) -> Void
    /// "Ready to sync · Synced 17:20" and the like, as under the sidebar row.
    let status: String
    let online: Bool
    let hasSynced: Bool
    let syncProblem: NotesModel.SyncProblem?
    let device: RecorderDevice?
    let deviceRead: Date?
    let wifiReading: NotesModel.WiFiReading?
    let noteCount: Int
    let screenshots: [URL]
    let screenshotTitle: (URL) -> String
    let openScreenshot: (URL) -> Void
    /// True when Ideas can see this Recorder over Bluetooth.
    let nearby: Bool
    let setUpWiFi: () -> Void
    /// Nil while the Recorder isn't reachable over Wi‑Fi. Saving returns
    /// the error to show, or nil.
    var saveWiFi: ((String, String) async -> String?)? = nil
    var removeWiFi: ((String) -> Void)? = nil
    /// Nil while the Recorder isn't reachable over Wi‑Fi. Saving returns
    /// the error to show, or nil.
    var saveAPIKey: ((String) async -> String?)? = nil
    var removeAPIKey: (() -> Void)? = nil
    var checkAPIKey: (() async -> Void)? = nil
    /// Nil while the Recorder isn't reachable over Wi‑Fi.
    let setRadioStation: ((Int) -> Void)?
    /// Every note, and the audio of those on this Mac, for the processing costs.
    var notes: [LibraryNote] = []
    var audio: [UUID: URL] = [:]
    var spokenReflectionIDs: Set<UUID> = []
    /// The Mac's matching of notes to projects: its card in the processing flow, and its settings below.
    var routing: (card: (_ matched: Int) -> AnyView, settings: (_ isOpen: Binding<Bool>) -> AnyView)? = nil
    @State private var durations: [UUID: Double] = [:]
    @State private var editingWiFi = false
    @State private var showConnectionInfo = false
    @State private var wifiForm: WiFiForm?
    @State private var removing: String?
    /// The function whose settings are open below the processing flow; one at a time.
    @State private var openFunction: Function?
    private enum Function { case transcribe, routing }
    @State private var editingKey = false
    @State private var removingKey = false
    @State private var checkingKey = false
    @State private var screenshotColumns = 1
    @State private var showAllScreenshots = false
    @FocusState private var nameFocused: Bool

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 20) {
                header
                if (syncProblem != nil && !(sleepingAfterSetup && syncProblem?.mayNeedSameNetwork == true))
                    || (device != nil && nearby && !online) {
                    syncHelp
                }
                // Nothing read yet: one way forward instead of empty sections.
                if device == nil {
                    firstConnection
                } else {
                    storage
                }
                // The network is set up once, so it comes late.
                if device != nil || !notes.isEmpty {
                    processing
                    screenshotGrid
                }
                if device != nil {
                    wifi
                    radio
                }
            }
            .groupBoxStyle(RecorderSectionStyle())
            .frame(maxWidth: 660, alignment: .leading)
            .padding(.horizontal, 32).padding(.bottom, 32)
            // The title's cap height in line with the sidebar's selected row.
            .padding(.top, DetailLayout.titleTop)
            .frame(maxWidth: .infinity, alignment: .center)
            // A click beside the name ends editing it, which a Mac text field doesn't do by itself.
            .background {
                Color.clear.contentShape(.rect).onTapGesture { nameFocused = false }
            }
        }
    }

    /// Until the Recorder was read over Wi‑Fi once.
    private var firstConnection: some View {
        ContentUnavailableView {
            Label(online ? "Reading the Recorder…" : nearby ? "Wi-Fi Connection Unknown" : "Asleep",
                  systemImage: online ? "wifi" : nearby ? "wifi.slash" : "moon.zzz")
        } description: {
            if nearby {
                Text("Ideas can see the Recorder over Bluetooth. It may be on a different Wi-Fi network. Connect it to the same local network as this device.")
            } else if !online {
                Text("Wake the Recorder to connect it.")
            }
        } actions: {
            if !sleepingAfterSetup {
                Button("Set Up Wi-Fi…", action: setUpWiFi)
                    .buttonStyle(.borderedProminent)
                    .controlSize(.large)
            }
        }
        .frame(maxWidth: .infinity, minHeight: 320)
    }

    private func unread(_ what: String) -> String {
        nearby ? "Shows once the Recorder is on the same Wi‑Fi." : "Wake the Recorder to read its \(what)."
    }

    private var header: some View {
        VStack(alignment: .leading, spacing: 6) {
            EditableTitle(name: name, announcedName: announcedName, focused: $nameFocused, save: rename)
                .id(announcedName)
            HStack(spacing: 12) {
                Label(status, systemImage: online ? "wifi" : nearby ? "dot.radiowaves.left.and.right" : "moon.zzz")
                    .lineLimit(1)
                    .help(status)
                connectionInfoButton
                if let battery = device?.battery {
                    Label("\(battery) %", systemImage: batterySymbol(battery))
                }
            }
            .foregroundStyle(.secondary)
        }
    }

    private var syncHelp: some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 10) {
                if let syncProblem {
                    Text(syncProblem.reason)
                }
                if nearby || syncProblem?.mayNeedSameNetwork == true {
                    Text("To sync, connect the Recorder and this device to the same Wi-Fi network.")
                }
                if !nearby && !online {
                    Text("Wake the Recorder, then try syncing again.")
                }
            }
            .font(.callout)
            .foregroundStyle(.secondary)
        } label: {
            Label(syncProblem == nil ? "Recorder nearby over Bluetooth" : "Get sync working",
                  systemImage: syncProblem == nil ? "dot.radiowaves.left.and.right" : "arrow.trianglehead.clockwise")
        }
    }

    private var connectionInfoButton: some View {
        Button {
            showConnectionInfo.toggle()
        } label: {
            Image(systemName: "info.circle")
        }
        .buttonStyle(.borderless)
        .accessibilityLabel("About Recorder connections")
        .help("About Recorder connections")
        .popover(isPresented: $showConnectionInfo) {
            VStack(alignment: .leading, spacing: 14) {
                Text("Recorder connections").font(.headline)
                connectionFeature("Wi-Fi", symbol: "wifi",
                                  detail: "Syncs notes, audio, and screenshots. Reads storage and lets you change Recorder settings. Both devices need access to the same local network.")
                connectionFeature("Bluetooth", symbol: "dot.radiowaves.left.and.right",
                                  detail: "Finds the Recorder and sets up Wi-Fi. A paired connection also authorizes deletion requests during Wi-Fi sync.")
                connectionFeature("USB", symbol: "cable.connector",
                                  detail: "Lets Ideas on a Mac open Connect on the Recorder. Note sync uses Wi-Fi.")
                Divider()
                Text(announcedName).font(.caption).foregroundStyle(.secondary)
                if let deviceRead {
                    Text("Device details last read \(deviceRead.formatted(date: .abbreviated, time: .shortened))")
                        .font(.caption).foregroundStyle(.secondary)
                }
            }
            .padding(18)
            .frame(idealWidth: 320, maxWidth: 340, alignment: .leading)
            .presentationCompactAdaptation(.popover)
        }
    }

    private func connectionFeature(_ title: String, symbol: String, detail: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Label(title, systemImage: symbol).font(.callout.weight(.semibold))
            Text(detail).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }

    private var storage: some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 10) {
                if let storage = device?.storage, storage.total > 0 {
                    StorageBar(storage: storage)
                    HStack {
                        Text("\(bytes(storage.used)) of \(bytes(storage.total)) used")
                        Spacer()
                        Text("\(bytes(storage.free)) free").foregroundStyle(.secondary)
                    }
                    .font(.callout)
                    if storage.audio != nil, storage.generated != nil {
                        HStack(spacing: 14) {
                            StorageLegendItem(title: "Recordings", bytes: storage.audio, color: StorageBar.audio,
                                              parts: storage.parts(of: .recordings))
                            StorageLegendItem(title: "Generated", bytes: storage.generated, color: StorageBar.generated,
                                              parts: storage.parts(of: .generated))
                            StorageLegendItem(title: "Screenshots", bytes: storage.screenshots,
                                              color: StorageBar.screenshots, parts: storage.parts(of: .screenshots))
                            StorageLegendItem(title: "Other", bytes: storage.other, color: StorageBar.other,
                                              parts: storage.parts(of: .other))
                        }
                        .font(.caption)
                    }
                } else {
                    Text(online ? "Reading storage…" : unread("storage"))
                        .foregroundStyle(.secondary)
                }
                Divider()
                HStack {
                    Label("\(noteCount) notes", systemImage: "waveform")
                    Spacer()
                    Label("\(screenshots.count) screenshots", systemImage: "photo")
                }
                .font(.callout).foregroundStyle(.secondary)
            }
            .padding(6)
        } label: {
            SectionTitle("Storage", symbol: "sdcard")
        }
    }

    private var canEditWiFi: Bool { saveWiFi != nil || nearby }
    private var sleepingAfterSetup: Bool {
        !online && !nearby && (hasSynced || device?.wifi.saved.isEmpty == false)
    }

    /// The saved networks, the connected one first; Edit adds, removes or
    /// changes their passwords.
    private var wifi: some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 10) {
                if let wifi = device?.wifi {
                    TimelineView(.periodic(from: .now, by: 15)) { timeline in
                        wifiNetworks(saved: wifi.saved, current: wifiReading?.current(at: timeline.date))
                    }
                    if editingWiFi && canEditWiFi {
                        Button {
                            if saveWiFi != nil { wifiForm = WiFiForm(ssid: "", isNew: true) } else { setUpWiFi() }
                        } label: {
                            HStack(spacing: 8) {
                                Image(systemName: "plus.circle.fill").frame(width: 20)
                                Text("Add Network…")
                            }
                        }
                        .buttonStyle(.borderless)
                        .disabled(wifi.saved.count >= 5)
                        .help(wifi.saved.count >= 5 ? "The Recorder keeps up to five networks." : "")
                    }
                } else {
                    Text(unread("Wi‑Fi")).foregroundStyle(.secondary)
                }
            }
            .padding(6)
            .frame(maxWidth: .infinity, alignment: .leading)
            .animation(.default, value: editingWiFi)
        } label: {
            HStack {
                SectionTitle("Wi‑Fi", symbol: "wifi")
                Spacer()
                if canEditWiFi {
                    Button(editingWiFi ? "Done" : "Edit") { editingWiFi.toggle() }
                        .buttonStyle(.borderless)
                }
            }
        }
        .onChange(of: canEditWiFi) { if !canEditWiFi { editingWiFi = false } }
        .sheet(item: $wifiForm) { form in
            WiFiFormSheet(form: form) { ssid, password in
                await saveProblem(saveWiFi.map { save in { await save(ssid, password) } },
                                  offline: "Wake the Recorder on Wi‑Fi to save networks.")
            }
        }
        .confirmationDialog("Remove \(removing ?? "")?", isPresented: Binding(
            get: { removing != nil }, set: { if !$0 { removing = nil } }
        )) {
            Button("Remove", role: .destructive) {
                if let removing { removeWiFi?(removing) }
                removing = nil
            }
        } message: {
            if removing == wifiReading?.current(at: .now)?.ssid {
                Text("The Recorder is connected to this network now. It stays connected until it next reconnects.")
            } else {
                Text("The Recorder won't join this network anymore.")
            }
        }
    }

    private func wifiNetworks(saved: [String], current: RecorderDevice.WiFi?) -> some View {
        let connected = current?.ssid
        let saved = current?.saved ?? saved
        let networks = (connected.map { [$0] } ?? []) + saved.filter { $0 != connected }
        return VStack(alignment: .leading, spacing: 10) {
            if sleepingAfterSetup && saved.isEmpty {
                Label("Available when awake", systemImage: "moon.zzz").foregroundStyle(.secondary)
            } else if connected == nil && !sleepingAfterSetup {
                wifiDisconnected
            }
            if current != nil || sleepingAfterSetup || (editingWiFi && canEditWiFi) {
                if current == nil && !saved.isEmpty {
                    Text(sleepingAfterSetup ? "Saved networks" : "Saved networks · last read from the Recorder")
                        .font(.caption).foregroundStyle(.secondary)
                }
                ForEach(networks, id: \.self) { ssid in
                    wifiRow(ssid, connected: ssid == connected, rssi: current?.rssi, ip: current?.ip,
                            removable: saved.count > 1 && saved.contains(ssid))
                }
            }
        }
    }

    private var wifiDisconnected: some View {
        let status = Label("Not connected", systemImage: "wifi.slash")
            .foregroundStyle(.secondary)
            .help("Ideas has no verified Wi-Fi connection to this Recorder.")
        return ViewThatFits(in: .horizontal) {
            HStack(spacing: 12) {
                status.fixedSize()
                Spacer(minLength: 0)
                wifiRecovery.fixedSize()
            }
            VStack(alignment: .leading, spacing: 6) {
                status
                wifiRecovery
            }
        }
    }

    private var wifiRecovery: some View {
        Button("Set Up Wi-Fi…", action: setUpWiFi)
            .buttonStyle(.borderedProminent)
    }

    private func wifiRow(_ ssid: String, connected: Bool, rssi: Int?, ip: String?, removable: Bool) -> some View {
        HStack(spacing: 8) {
            // One leading control: Remove while editing, else the signal.
            Group {
                if editingWiFi {
                    Button {
                        removing = ssid
                    } label: {
                        Image(systemName: "minus.circle.fill").foregroundStyle(removable ? .red : .secondary)
                    }
                    .buttonStyle(.borderless)
                    .disabled(!removable || removeWiFi == nil)
                    .help(removable ? "Remove \(ssid)" : "The Recorder keeps at least one network.")
                } else {
                    Image(systemName: "wifi", variableValue: connected ? signal(rssi) : 1)
                        .foregroundStyle(connected ? Color.accentColor : Color.secondary)
                }
            }
            .frame(width: 20)
            Text(ssid).foregroundStyle(connected ? .primary : .secondary)
            Spacer()
            if editingWiFi {
                Button("Change Password…") { wifiForm = WiFiForm(ssid: ssid, isNew: false) }
                    .buttonStyle(.borderless)
                    .disabled(saveWiFi == nil)
            } else if connected, let ip {
                Text(ip).font(.callout.monospacedDigit()).foregroundStyle(.secondary)
                    .textSelection(.enabled)
            }
        }
    }

    private var processing: some View {
        let pipeline = ProcessingPipeline(notes: notes, durations: durations, spokenReflectionIDs: spokenReflectionIDs)
        return GroupBox {
            VStack(alignment: .leading, spacing: 12) {
                ProcessingPipelineView(pipeline: pipeline, showsTotal: false, routing: routing?.card)
                VStack(spacing: 0) {
                    Divider()
                    FunctionSettings(title: "Transcribe", symbol: "text.quote", tint: FlowTint.openAI,
                                     detail: pipeline.transcription.models.isEmpty ? "Not used yet"
                                         : pipeline.transcription.models.joined(separator: ", "),
                                     problem: keyProblem, isOpen: isOpen(.transcribe)) {
                        apiKey
                    }
                    .task(id: device?.openai?.hint) {
                        // A key nobody has tried yet: ask once, so its state is known.
                        if let key = device?.openai, key.configured, key.status == .unknown { await checkKey() }
                    }
                    Divider()
                    if let routing {
                        routing.settings(isOpen(.routing))
                        Divider()
                    }
                }
                // Last, like Storage's footer: what all of the above cost.
                HStack(spacing: 8) {
                    Label("Total so far", systemImage: "dollarsign.circle")
                    Spacer()
                    Text(ProcessingPipelineView.dollars(pipeline.total)).monospacedDigit()
                        .help("Estimated from OpenAI list prices.")
                    Link("Usage", destination: URL(string: "https://platform.openai.com/usage")!)
                        .help("Open your OpenAI usage and billing")
                }
                .font(.callout).foregroundStyle(.secondary)
                .padding(.horizontal, 10)
            }
            .padding(6)
        } label: {
            SectionTitle("Processing", symbol: "point.3.connected.trianglepath.dotted")
        }
        // Audio lengths price the transcriptions; read them off the main thread.
        .task(id: audio.count) {
            let files = audio
            durations = await Task.detached(priority: .utility) {
                var lengths: [UUID: Double] = [:]
                for (id, url) in files {
                    guard let file = try? AVAudioFile(forReading: url),
                          file.processingFormat.sampleRate > 0 else { continue }
                    lengths[id] = Double(file.length) / file.processingFormat.sampleRate
                }
                return lengths
            }.value
        }
    }

    /// The OpenAI key every priced stage above runs on, and whether it works.
    private func isOpen(_ function: Function) -> Binding<Bool> {
        Binding { openFunction == function } set: { openFunction = $0 ? function : nil }
    }

    /// Why nothing gets transcribed, as far as the key is the reason.
    private var keyProblem: String? {
        guard let key = device?.openai else { return nil }
        guard key.configured else { return "No API key" }
        return switch key.status {
        case .invalid: "Key rejected"
        case .nocredit: "Out of credit"
        default: nil
        }
    }

    private var apiKey: some View {
        let key = device?.openai
        let title = Text("OpenAI API Key")
            .help("Transcription, titles, formatting and reflections on the Recorder run on this key. Ideas gives the key you add here to all your Recorders.")
        return ViewThatFits(in: .horizontal) {
            // One line: title and status leading, the key and its actions trailing.
            HStack(spacing: 8) {
                title.fixedSize()
                if let key { keyStatus(key).fixedSize() }
                Spacer(minLength: 0)
                keyActions(key).fixedSize()
            }
            VStack(alignment: .leading, spacing: 4) {
                HStack(spacing: 8) {
                    title
                    Spacer()
                    keyActions(key)
                }
                if let key { keyStatus(key) }
            }
        }
        .sheet(isPresented: $editingKey) {
            APIKeySheet(replacing: key?.configured == true) { value in
                await saveProblem(saveAPIKey.map { save in { await save(value) } },
                                  offline: "Wake the Recorder on Wi‑Fi to save the key.")
            }
        }
        .confirmationDialog("Remove the API key?", isPresented: $removingKey) {
            Button("Remove", role: .destructive) { removeAPIKey?() }
        } message: {
            Text("The Recorder can't transcribe or write titles until you add a key again. Other Recorders keep theirs, but Ideas no longer gives it to new ones.")
        }
    }

    @ViewBuilder
    private func keyActions(_ key: RecorderDevice.OpenAIKey?) -> some View {
        let offline = "Wake the Recorder on Wi‑Fi to change or check its key."
        HStack(spacing: 8) {
            if let key {
                if key.configured {
                    Text("sk-…\(key.hint ?? "")").font(.callout.monospaced()).foregroundStyle(.secondary)
                        .help("The last four characters of the key saved on the Recorder.")
                }
                Button(key.configured ? "Change…" : "Add Key…") { editingKey = true }
                    .disabled(saveAPIKey == nil)
                if key.configured {
                    Button("Remove…", role: .destructive) { removingKey = true }
                        .disabled(removeAPIKey == nil)
                }
            } else {
                Text(device == nil ? "Wake the Recorder to read it." : "Update the Recorder to manage it here.")
                    .foregroundStyle(.secondary)
            }
        }
        // On the group, not the disabled buttons, which don't show tooltips.
        .help(key != nil && saveAPIKey == nil ? offline : "")
    }

    @ViewBuilder
    private func keyStatus(_ key: RecorderDevice.OpenAIKey) -> some View {
        HStack(spacing: 6) {
            if !key.configured {
                status("Not set: the Recorder can't transcribe", symbol: "exclamationmark.triangle.fill", tint: .orange)
            } else if checkingKey || key.checking == true {
                ProgressView().controlSize(.mini)
                Text("Checking…")
            } else {
                switch key.status {
                case .working:
                    status("Working", symbol: "checkmark.circle.fill", tint: .green)
                case .invalid:
                    status("Rejected by OpenAI: replace the key", symbol: "xmark.octagon.fill", tint: .red)
                case .nocredit:
                    status("Out of credit", symbol: "exclamationmark.triangle.fill", tint: .orange)
                    Link("Add Credit", destination: URL(string: "https://platform.openai.com/settings/organization/billing/overview")!)
                case .ratelimited:
                    status("Rate limited: retrying later", symbol: "clock.fill", tint: .yellow)
                case .unknown, nil:
                    status("Not checked yet", symbol: "circle.dashed", tint: .secondary)
                }
                if let checked = key.checked, key.status != .unknown {
                    Text("· \(Date(timeIntervalSince1970: checked).formatted(.relative(presentation: .named)))")
                        .help("When OpenAI last answered on this key.")
                }
                if key.status != nil, checkAPIKey != nil {
                    Button("Check") { Task { await checkKey() } }
                        #if os(macOS)
                        .buttonStyle(.link)
                        #else
                        .buttonStyle(.borderless)
                        #endif
                        .help("Ask OpenAI once (a fraction of a cent) whether the key works and has credit.")
                }
            }
        }
        .font(.callout).foregroundStyle(.secondary)
    }

    private func status(_ text: String, symbol: String, tint: some ShapeStyle) -> some View {
        Label {
            Text(text)
        } icon: {
            Image(systemName: symbol).foregroundStyle(tint)
        }
    }

    private func checkKey() async {
        guard let checkAPIKey, !checkingKey else { return }
        checkingKey = true
        await checkAPIKey()
        checkingKey = false
    }

    private var radio: some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 8) {
                if let radio = device?.radio {
                    HStack {
                        Text("Station")
                        Spacer()
                        Picker("Station", selection: Binding(
                            get: { radio.station },
                            set: { setRadioStation?($0) }
                        )) {
                            ForEach(Array(radio.stations.enumerated()), id: \.offset) { index, name in
                                Text(name).tag(index)
                            }
                        }
                        .pickerStyle(.menu)
                        .labelsHidden()
                        .fixedSize()
                        .disabled(setRadioStation == nil)
                        .help(setRadioStation == nil ? "Wake the Recorder on Wi‑Fi to change the station." : "")
                    }
                } else {
                    Text(unread("radio station")).foregroundStyle(.secondary)
                }
            }
            .padding(6)
            .frame(maxWidth: .infinity, alignment: .leading)
        } label: {
            SectionTitle("Radio", symbol: "radio")
        }
    }

    private var screenshotGrid: some View {
        let minimumWidth: CGFloat = 64
        let spacing: CGFloat = 10
        let previewCount = screenshotColumns
        let columns = Array(repeating: GridItem(.flexible(maximum: 80), spacing: spacing), count: screenshotColumns)
        return GroupBox {
            if screenshots.isEmpty {
                Text("Press Select and Switch together on the Recorder to take a screenshot.")
                    .foregroundStyle(.secondary).frame(maxWidth: .infinity, alignment: .leading).padding(6)
            } else {
                LazyVGrid(columns: columns, alignment: .leading, spacing: spacing) {
                    ForEach(screenshots.prefix(showAllScreenshots ? screenshots.count : previewCount), id: \.self) { file in
                        ScreenshotTile(file: file, title: screenshotTitle(file))
                            .screenshotDrag { ScreenshotExport(of: file) }
                            .onTapGesture { openScreenshot(file) }
                            .accessibilityAddTraits(.isButton)
                            .accessibilityAction { openScreenshot(file) }
                            .contextMenu {
                                if Platform.canReveal { Button("Show in Finder") { Platform.reveal(file) } }
                            }
                            .help("\(screenshotTitle(file)) · drag to export")
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .onGeometryChange(for: Int.self) { geometry in
                    max(1, Int((geometry.size.width + spacing) / (minimumWidth + spacing)))
                } action: { count in
                    screenshotColumns = count
                }
                .padding(6)
            }
            if !online && !sleepingAfterSetup {
                Text("To sync new screenshots, open Settings → Connect on the Recorder while it’s on Wi‑Fi.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(6)
            }
        } label: {
            HStack {
                SectionTitle("Screenshots", symbol: "photo.on.rectangle")
                Spacer()
                if screenshots.count > previewCount {
                    Button(showAllScreenshots ? "Show Less" : "Show More") { showAllScreenshots.toggle() }
                        .buttonStyle(.borderless)
                }
            }
        }
    }

    private func bytes(_ value: Int64) -> String {
        value.formatted(.byteCount(style: .file))
    }

    private func batterySymbol(_ percent: Int) -> String {
        switch percent {
        case ..<13: "battery.0percent"
        case ..<38: "battery.25percent"
        case ..<63: "battery.50percent"
        case ..<88: "battery.75percent"
        default: "battery.100percent"
        }
    }

    /// -90 dBm and below is one bar, -50 and above is full.
    private func signal(_ rssi: Int?) -> Double {
        guard let rssi else { return 1 }
        return min(1, max(0.1, Double(rssi + 90) / 40))
    }
}

/// Used space split by type when known, else one bar.
private struct StorageBar: View {
    static let audio = Color.accentColor
    static let generated = Color.orange
    static let screenshots = Color.purple
    static let other = Color.gray

    let storage: RecorderDevice.Storage

    var body: some View {
        GeometryReader { proxy in
            let total = Double(max(storage.total, 1))
            let width = proxy.size.width
            HStack(spacing: 0) {
                if let audio = storage.audio, let generated = storage.generated {
                    // Small parts keep a sliver so every colour in the legend shows.
                    let part = { (bytes: Int64?) in bytes.map { $0 > 0 ? max(3, width * Double($0) / total) : 0 } ?? 0 }
                    Self.audio.frame(width: part(audio))
                    Self.generated.frame(width: part(generated))
                    Self.screenshots.frame(width: part(storage.screenshots))
                    Self.other.frame(width: part(storage.other))
                } else {
                    Self.audio.frame(width: width * Double(storage.used) / total)
                }
                Spacer(minLength: 0)
            }
            .background(.quaternary)
            .clipShape(Capsule())
        }
        .frame(height: 10)
    }
}

/// A screenshot with its markup, at its own 1:1 e‑paper proportions, crisp when scaled.
/// Read when the gallery appears: drawing happens on another page, so it is never out of date.
private struct ScreenshotTile: View {
    let file: URL
    let title: String

    var body: some View {
        Group {
            if let image = ScreenshotMarkupModel.picture(of: file) {
                let pixels = CGSize(width: image.width, height: image.height)
                Image(decorative: image, scale: 1)
                    .interpolation(.none)
                    .resizable()
                    .aspectRatio(pixels, contentMode: .fit)
            } else {
                Color.secondary.opacity(0.1).aspectRatio(1, contentMode: .fit)
            }
        }
        .border(.separator)
        .contentShape(Rectangle())
        .accessibilityLabel(title)
    }
}

/// A network to add, or a saved one whose password changes.
struct WiFiForm: Identifiable {
    var ssid: String
    var isNew: Bool
    var id: String { isNew ? "new" : ssid }
}

private struct WiFiFormSheet: View {
    let form: WiFiForm
    /// Returns the error to show, or nil once the Recorder saved it.
    let save: (String, String) async -> String?
    @Environment(\.dismiss) private var dismiss
    @State private var ssid = ""
    @State private var password = ""
    @State private var saving = false
    @State private var error: String?

    private var valid: Bool {
        let name = ssid.trimmingCharacters(in: .whitespaces)
        return !name.isEmpty && name.utf8.count <= 32 && (password.isEmpty || (8...63).contains(password.utf8.count))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text(form.isNew ? "Add Network" : "Change Password").font(.headline)
            Form {
                if form.isNew {
                    TextField("Network", text: $ssid)
                } else {
                    LabeledContent("Network", value: form.ssid)
                }
                SecureField("Password", text: $password)
            }
            Text("Leave the password empty for an open network.")
                .font(.caption).foregroundStyle(.secondary)
            if let error {
                Text(error).font(.caption).foregroundStyle(.red)
            }
            HStack {
                Spacer()
                Button("Cancel", role: .cancel) { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button(saving ? "Saving…" : "Save") {
                    saving = true
                    Task {
                        error = await save(ssid.trimmingCharacters(in: .whitespaces), password)
                        saving = false
                        if error == nil { dismiss() }
                    }
                }
                .keyboardShortcut(.defaultAction)
                .disabled(!valid || saving)
            }
        }
        .padding(20)
        .frame(width: 360)
        .onAppear { ssid = form.ssid }
    }
}

/// The problem to show after saving on the Recorder, or nil once saved. `save` is nil
/// while the Recorder can't be reached. `save?() ?? offline` would be wrong here: saving
/// returns nil when it worked, so every success would read as unreachable.
@MainActor
func saveProblem(_ save: (() async -> String?)?, offline: String) async -> String? {
    guard let save else { return offline }
    return await save()
}

/// Adds or replaces the Recorder's OpenAI API key. The key goes straight to
/// the Recorder; this app never stores it.
private struct APIKeySheet: View {
    let replacing: Bool
    /// Returns the error to show, or nil once the Recorder saved it.
    let save: (String) async -> String?
    @Environment(\.dismiss) private var dismiss
    @State private var key = ""
    @State private var saving = false
    @State private var error: String?

    private var trimmed: String { key.trimmingCharacters(in: .whitespacesAndNewlines) }
    private var valid: Bool { trimmed.hasPrefix("sk-") && (20...200).contains(trimmed.count) && !trimmed.contains(" ") }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text(replacing ? "Change API Key" : "Add API Key").font(.headline)
            Form {
                SecureField("API Key", text: $key, prompt: Text("sk-…"))
            }
            Text("Create a key at platform.openai.com. It's saved on the Recorder only.")
                .font(.caption).foregroundStyle(.secondary)
            if let error {
                Text(error).font(.caption).foregroundStyle(.red)
            }
            HStack {
                Link("Get a Key", destination: URL(string: "https://platform.openai.com/api-keys")!)
                Spacer()
                Button("Cancel", role: .cancel) { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button(saving ? "Saving…" : "Save") {
                    saving = true
                    Task {
                        error = await save(trimmed)
                        saving = false
                        if error == nil { dismiss() }
                    }
                }
                .keyboardShortcut(.defaultAction)
                .disabled(!valid || saving)
            }
        }
        .padding(20)
        .frame(width: 380)
    }
}

/// A section's heading: a fixed-width symbol slot, so every title starts at
/// the same x whatever the glyph's width.
struct SectionTitle: View {
    let title: String
    let symbol: String
    init(_ title: String, symbol: String) { self.title = title; self.symbol = symbol }

    var body: some View {
        HStack(spacing: 8) {
            Image(systemName: symbol).frame(width: 16)
            Text(title).fontWeight(.semibold)
        }
    }
}

/// The Recorder's name, edited in place: the pointer reveals a field behind it, a click types into it.
/// Return and leaving the field save, Escape doesn't.
private struct EditableTitle: View {
    let name: String
    let announcedName: String
    let focused: FocusState<Bool>.Binding
    let save: (String) -> Void
    @State private var draft: String?
    @State private var isHovered = false

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 8) {
            Button {
                draft = name
            } label: {
                // Also gives the field its width while typing.
                Text(draft.map { $0.isEmpty ? announcedName : $0 } ?? name)
                    .lineLimit(draft == nil ? nil : 1)
                    .opacity(draft == nil ? 1 : 0)
                    .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .disabled(draft != nil)
            .accessibilityHidden(draft != nil)
            .accessibilityHint("Renames this Recorder on this \(ThisDevice.name)")
            .overlay(alignment: .leading) {
                if draft != nil { field }
            }
            #if !os(macOS)
            // Nothing hovers here, so a pencil tells that the name can be changed.
            if draft == nil {
                Image(systemName: "pencil").foregroundStyle(.secondary).accessibilityHidden(true)
            }
            #endif
        }
        .font(.largeTitle.bold())
        .background {
            // Drawn outside the text, so that the title stays in line with the page.
            RoundedRectangle(cornerRadius: 8)
                .fill(.quaternary.opacity(draft == nil ? 0.6 : 0.3))
                .strokeBorder(draft == nil ? AnyShapeStyle(.separator) : AnyShapeStyle(.tint), lineWidth: draft == nil ? 1 : 2)
                .padding(.horizontal, -8).padding(.vertical, -3)
                .opacity(isHovered || draft != nil ? 1 : 0)
        }
        .onHover { isHovered = $0 }
        .animation(.easeOut(duration: 0.12), value: isHovered)
        .help("Rename this Recorder on this \(ThisDevice.name)")
        .onDisappear(perform: commit)
    }

    private var field: some View {
        TextField("Name", text: Binding(get: { draft ?? "" }, set: { if draft != nil { draft = $0 } }), prompt: Text(announcedName))
            .textFieldStyle(.plain)
            .focused(focused)
            .onAppear { focused.wrappedValue = true }
            .onSubmit(commit)
            .onKeyPress(.escape) {
                draft = nil
                return .handled
            }
            .onChange(of: focused.wrappedValue) { _, now in
                if !now { commit() }
            }
    }

    private func commit() {
        guard let typed = draft else { return }
        draft = nil
        if typed != name { save(typed) }
    }
}

/// The page's sections: a header and a rounded box, both inset the same on
/// either side, so header controls (Edit) line up with the content's edge.
struct RecorderSectionStyle: GroupBoxStyle {
    static let inset: CGFloat = 5

    func makeBody(configuration: Configuration) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            configuration.label
                .font(.callout)
                .padding(.horizontal, Self.inset + 6)
            configuration.content
                .padding(Self.inset)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.quaternary.opacity(0.5), in: RoundedRectangle(cornerRadius: 12, style: .continuous))
        }
    }
}

/// A storage kind in the legend; click it to see what it is made of.
private struct StorageLegendItem: View {
    let title: String
    let bytes: Int64?
    let color: Color
    let parts: [(title: String, bytes: Int64)]
    @State private var showingParts = false

    var body: some View {
        Button { showingParts = true } label: {
            HStack(spacing: 5) {
                Circle().fill(color).frame(width: 7, height: 7)
                Text("\(title) \((bytes ?? 0).formatted(.byteCount(style: .file)))").foregroundStyle(.secondary)
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .disabled(parts.isEmpty)
        .help(parts.isEmpty ? "" : "Show what \(title) is made of")
        .popover(isPresented: $showingParts) {
            VStack(alignment: .leading, spacing: 8) {
                Label { Text(title).font(.headline) } icon: { Circle().fill(color).frame(width: 9, height: 9) }
                Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 4) {
                    ForEach(parts, id: \.title) { part in
                        GridRow {
                            Text(part.title)
                            Text(part.bytes.formatted(.byteCount(style: .file)))
                                .monospacedDigit()
                                .foregroundStyle(.secondary)
                                .gridColumnAlignment(.trailing)
                        }
                    }
                }
                .font(.callout)
            }
            .padding()
            .presentationCompactAdaptation(.popover)
        }
    }
}
