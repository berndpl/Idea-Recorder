import AVFoundation
import EventKit
import AVFAudio
import SwiftUI

private enum SidebarItem: Hashable {
    case note(UUID)
    case screenshot(URL)
    case recorder(String)
}

private struct RecorderRow: Identifiable {
    /// The name the Recorder announces: its identity, on both links.
    let id: String
    var address: String?
    var bluetoothID: UUID?
    var paired = false
    /// Known, but neither nearby nor on Wi‑Fi.
    var asleep: Bool { address == nil && bluetoothID == nil }


}

struct ContentView: View {
    /// The Recorder whose notes and details show (`KnownRecorder.id`).
    @AppStorage("selectedRecorder") private var selectedRecorder = ""
    /// The Recorder being renamed, and what is typed so far.
    @State private var renaming: String?
    @State private var newName = ""
    @State private var schedule = SyncSchedule()
    /// Show the Recorder's plain transcript instead of its Markdown version.
    @AppStorage("ideas.inspectorTopicStyle") private var headerTopicStyle = VisualVariant.favorites[0].id
    @AppStorage("ideas.inspectorTopicText") private var headerTopicText = NoteInspector.TopicText.standard.rawValue
    @FocusState private var screenshotFocused: Bool
    @AppStorage(TranscriptPreference.plainKey) private var showPlainTranscript = false
    @AppStorage(RoutingSettings.thresholdKey) private var routingThreshold = RoutingSettings.defaultThreshold
    @AppStorage(ReflectionSettings.automaticKey) private var automaticReflections = true
    @AppStorage(ReflectionPerspective.selectedKey) private var reflectionPerspective = ReflectionPerspective.all[0].id
    @State private var selection: SidebarItem?
    /// The sidebar's selection on the Mac, where ⌘- and ⇧-click pick several
    /// notes; `selection` is its single item (nil while several are picked).
    @State private var selected: Set<SidebarItem> = []
    @State private var query = ""
    // Search stays hidden until the toolbar's magnifier (or ⌘F) opens it.
    @State private var searching = false
    @State private var showInspector = false
    @State private var showSettings = false
    /// The note whose places show on a map.
    @State private var mapNote: LibraryNote?
    /// The note whose row shows the session and project picker, from its context menu.
    @State private var routePickerNote: UUID?
    /// A note only this device still has: deleting it can't wait for a sync, so it asks first.
    /// Notes only on this device, waiting for "Delete" in the confirmation.
    @State private var confirmDelete: [LibraryNote] = []
    @Environment(\.openURL) private var openURL
    /// What was showing before a screenshot opened; its Back button returns there.
    @State private var screenshotReturn: SidebarItem?
    @State private var screenshotMarkup = ScreenshotMarkupModel()
    @State private var drawingOnScreenshot = false
    @FocusState private var searchFocused: Bool
    @State private var model = NotesModel()
    @State private var discovery = RecorderDiscovery()
    @State private var presence = RecorderPresence()
    private struct WiFiSetupRequest: Identifiable { let id: String }
    @State private var wifiSetupRequest: WiFiSetupRequest?
    @State private var wifiSetup: RecorderWiFiSetup?
    #if os(macOS)
    @State private var wired = WiredRecorder()
    #endif

    /// Every Recorder this device knows or sees, one row each. An asleep one keeps its row,
    /// so presence coming and going never removes the (often selected) row.
    private var rows: [RecorderRow] {
        var rows = model.book.recorders.map { RecorderRow(id: $0.id) }
        func edit(_ id: String, _ change: (inout RecorderRow) -> Void) {
            if !rows.contains(where: { $0.id == id }) { rows.append(RecorderRow(id: id)) }
            if let index = rows.firstIndex(where: { $0.id == id }) { change(&rows[index]) }
        }
        for nearby in presence.recorders {
            edit(nearby.name) { row in
                guard row.bluetoothID == nil || nearby.paired else { return }
                row.bluetoothID = nearby.id
                row.paired = nearby.paired
            }
        }
        for online in discovery.recorders { edit(online.name) { $0.address = online.address } }
        return rows.sorted { model.book.name(of: $0.id).localizedStandardCompare(model.book.name(of: $1.id)) == .orderedAscending }
    }

    private func row(_ recorder: String) -> RecorderRow? { rows.first { $0.id == recorder } }

    /// The selected Recorder: only its notes, screenshots and details show, everywhere.
    /// It stays the one selected while its notes are opened.
    private var current: String? {
        let rows = rows
        if rows.contains(where: { $0.id == selectedRecorder }) { return selectedRecorder }
        return (rows.first { !model.notes(of: $0.id).isEmpty } ?? rows.first)?.id
    }

    /// Keep the Recorder page alive behind a screenshot so its scroll position and grid stay in place.
    private var detailRecorder: String? {
        if case .recorder(let name) = selection { return name }
        if case .screenshot = selection, case .recorder(let name) = screenshotReturn { return name }
        return nil
    }

    private var currentNotes: [LibraryNote] { current.map { model.notes(of: $0) } ?? [] }

    /// Whatever is opened, also from a notification, brings its Recorder along.
    private func follow(_ item: SidebarItem?) {
        let owner: String? = switch item {
        case .recorder(let id): id
        case .note(let id): model.notes.first { $0.id == id }.flatMap { model.owner(of: $0) }
        case .screenshot(let file): model.owner(ofScreenshot: file)
        case nil: nil
        }
        guard let owner, owner != selectedRecorder else { return }
        selectedRecorder = owner
    }

    /// Deletions travel over the paired Bluetooth link, never Wi‑Fi: that Recorder
    /// must be nearby. Nil when nothing waits to be deleted on it.
    private func deletionLink(for row: RecorderRow) -> BluetoothNoteLink? {
        guard canDelete(on: row), let id = row.bluetoothID else { return nil }
        return presence.noteLink(for: id)
    }

    private func canDelete(on row: RecorderRow) -> Bool { row.paired && model.pendingDeletions(of: row.id) > 0 }

    private var filtered: [LibraryNote] {
        guard !query.isEmpty else { return currentNotes }
        return currentNotes.filter {
            $0.title.localizedStandardContains(query)
                || ($0.insights.map { "\($0.title) \($0.topic) \($0.takeaways.joined(separator: " "))" }?
                    .localizedStandardContains(query) ?? false)
                || ($0.transcript?.localizedStandardContains(query) ?? false)
                || String($0.number).contains(query)
        }
    }

    /// Several notes can be picked on the Mac (⌘- or ⇧-click) to delete together.
    @ViewBuilder private var sidebarListBody: some View {
        #if os(macOS)
        List(selection: $selected) { sidebarSections }
        #else
        List(selection: $selection) { sidebarSections }
        #endif
    }

    @ViewBuilder private var sidebarSections: some View {
        Section("Recorders") {
            if rows.isEmpty {
                Label(presence.message ?? "No Recorder nearby", systemImage: "dot.radiowaves.left.and.right")
                    .font(.callout).foregroundStyle(.secondary)
            }
            // Status only: each Recorder connects and syncs on its own when it wakes.
            // Asleep, its notes and details stay one click away.
            ForEach(rows) { recorder in
                // A sidebar Label: the List tints its icon and inverts it on selection.
                Label {
                    VStack(alignment: .leading, spacing: 2) {
                        HStack(spacing: 6) {
                            // The ending tells Recorders apart, so a long name is cut in the middle.
                            Text(model.book.name(of: recorder.id)).lineLimit(1).truncationMode(.middle)
                            if canConnect(recorder) {
                                Spacer(minLength: 0)
                                Button("Connect…") { openWiFiSetup(recorder) }
                                    .buttonStyle(SidebarRowButtonStyle())
                                    .fixedSize()
                                    .help("Opens Connect on the Recorder over the USB cable, then pairs and sets up Wi‑Fi.")
                            }
                        }
                        // One leading icon: the spinner while syncing, else the best
                        // link (Wi‑Fi over Bluetooth), or asleep. A fixed slot whose
                        // parts fade, so a sync never swaps views inside the row.
                        HStack(spacing: 4) {
                            let syncing = model.syncingRecorder == recorder.id
                            ZStack {
                                ProgressView().controlSize(.mini)
                                    .opacity(syncing ? 1 : 0)
                                Image(systemName: recorder.asleep ? "moon.zzz"
                                      : recorder.address != nil ? "wifi" : "dot.radiowaves.left.and.right")
                                    .opacity(syncing ? 0 : 1)
                            }
                            .help(recorder.asleep ? "Asleep"
                                  : recorder.address == nil ? "Bluetooth active"
                                  : recorder.bluetoothID != nil ? "Connected over Wi‑Fi · Bluetooth active"
                                  : "Connected over Wi‑Fi")
                            Text(subtitle(for: recorder, compact: true)).lineLimit(1)
                        }
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    }
                } icon: {
                    Image(.recorderDevice)
                }
                .labelStyle(CenteredIconLabelStyle())
                .help(
                    recorder.address == nil
                        ? "Syncs automatically once the Recorder is awake on Wi‑Fi."
                        : "Syncs automatically · ⌘R to sync now"
                )
                .tag(SidebarItem.recorder(recorder.id))
                .contextMenu {
                    Button("Rename…", systemImage: "pencil") { startRenaming(recorder.id) }
                    if recorder.bluetoothID != nil {
                        Button("Set Up Wi‑Fi…", systemImage: "wifi") { openWiFiSetup(recorder) }
                    }
                }
            }
        }
        Section(rows.count > 1 ? "Notes · \(current.map { model.book.name(of: $0) } ?? "")" : "Notes") {
            ForEach(filtered) { note in
                HStack(spacing: 8) {
                    VStack(alignment: .leading, spacing: 2) {
                        HStack(spacing: 5) {
                            Text(note.title).lineLimit(1)
                                .strikethrough(note.deletionRequested != nil)
                                .modifier(SidebarTitleStyle(dimmed: note.deletionRequested != nil))
                            if let language = note.translatedFrom {
                                LanguageBadge(code: language)
                            }
                            if note.hasNoSpeech {
                                NoSpeechMark()
                            }
                            // Every note is captured on the Recorder; what was made only
                            // on this device is marked in the inspector, not in the list.
                        }
                        // "Tasks · 19. Dec at 14:44": the category leads, plain like the date.
                        Group {
                            let category = note.classification.flatMap { classification in
                                !note.actions.isEmpty || classification.category == .idea
                                    ? classification.category.title : nil
                            }
                            if let date = note.created {
                                let when = Text(date, format: .dateTime.month(.abbreviated).day().hour().minute())
                                if let category { Text("\(category) · ") + when } else { when }
                            } else if let category {
                                Text(category)
                            } else {
                                // Every row keeps two lines: a row that changes height as
                                // a sync fills in its date leaves the sidebar's selection
                                // and context-menu outline on the old frame.
                                Text("No date yet")
                            }
                        }
                        .foregroundStyle(.secondary)
                        .font(.caption)
                        .lineLimit(1)
                    }
                    Spacer(minLength: 0)
                    if note.deletionRequested != nil {
                        Image(systemName: "trash")
                            .foregroundStyle(.secondary)
                            .help("Deleted from the Recorder at the next sync")
                    } else if let route = routeHint(note) {
                        // One action per row: the route wins; the rest are in the context menu.
                        route.modifier(InactiveGrayscale())
                    } else if let action = note.actions.first {
                        ActionIconButton(action: action) { run(action, on: note) }
                    }
                }
                .padding(.vertical, 3)
                .frame(maxWidth: .infinity, alignment: .leading)
                // Just synced: a soft glow that fades after a few seconds.
                .background {
                    RoundedRectangle(cornerRadius: 6)
                        .fill(Color.accentColor.opacity(model.freshlySynced.contains(note.id) ? 0.18 : 0))
                        .padding(.horizontal, -6)
                        .modifier(InactiveGrayscale())
                }
                .tag(SidebarItem.note(note.id))
                #if os(macOS)
                .popover(isPresented: Binding(get: { routePickerNote == note.id },
                                              set: { if !$0 { routePickerNote = nil } }),
                         arrowEdge: .trailing) {
                    RoutePicker(sessions: model.pickableSessions(), projects: model.pickableProjects) { suggestion in
                        routePickerNote = nil
                        model.launch(suggestion, of: note)
                    }
                }
                #endif
                .contextMenu {
                    #if os(macOS)
                    if let route = note.shownRoute(threshold: routingThreshold), let project = route.project {
                        if let session = route.session {
                            Button("Continue “\(session.menuTitle)”", systemImage: "arrow.turn.down.right") {
                                model.launchRoute(of: note)
                            }
                        }
                        Button("New \(route.tool.shortTitle) Session in \(project.name)", systemImage: "plus") {
                            model.launchRoute(of: note, startNew: true)
                        }
                    }
                    // Any session or project, matched or not.
                    Menu("Session", systemImage: "terminal") {
                        Button("Browse Sessions…") {
                            // After the menu closes, or the popover doesn't anchor.
                            DispatchQueue.main.async { routePickerNote = note.id }
                        }
                        // The suggested session is already "Continue" above.
                        let suggested = note.shownRoute(threshold: routingThreshold)?.session?.id
                        let recent = model.pickableSessions(limit: 6).filter { $0.session?.id != suggested }.prefix(5)
                        if !recent.isEmpty {
                            Divider()
                            ForEach(recent) { suggestion in
                                if let session = suggestion.session {
                                    Button("\(session.menuTitle) · \(suggestion.project.name)") {
                                        model.launch(suggestion, of: note)
                                    }
                                }
                            }
                        }
                    }
                    Divider()
                    #endif
                    ForEach(note.actions) { action in
                        Button(action.title, systemImage: action.systemImage) { run(action, on: note) }
                    }
                    if !note.actions.isEmpty { Divider() }
                    deleteButton(note)
                }
                .swipeActions(edge: .trailing) { deleteButton(note) }
            }
        }
    }

    private var sidebarList: some View {
        sidebarListBody
        .listStyle(.sidebar)
        #if os(macOS)
        .onDeleteCommand { delete(selectedNotes) }
        // One item picked stands for `selection`; several leave it empty.
        .onChange(of: selected) { _, picked in
            let single = picked.count == 1 ? picked.first : nil
            if selection != single { selection = single }
        }
        .onChange(of: selection) { _, item in
            let wanted: Set<SidebarItem> = item.map { [$0] } ?? []
            if selected != wanted, !(item == nil && selected.count > 1) { selected = wanted }
        }
        #endif
        .confirmationDialog(confirmDelete.count == 1 ? "Delete this note?" : "Delete \(confirmDelete.count) notes?",
                            isPresented: Binding(get: { !confirmDelete.isEmpty }, set: { if !$0 { confirmDelete = [] } })) {
            Button("Delete", role: .destructive) {
                for note in confirmDelete { model.markForDeletion(note.id) }
                confirmDelete = []
            }
        } message: {
            Text(confirmDelete.count == 1
                 ? "The Recorder no longer has it, so it is deleted from this device right away."
                 : "The Recorder no longer has them, so they are deleted from this device right away.")
        }
    }

    /// The notes picked in the sidebar: several on the Mac, else the one open.
    private var selectedNotes: [LibraryNote] {
        #if os(macOS)
        let items = selected.isEmpty ? Set(selection.map { [$0] } ?? []) : selected
        #else
        let items: Set<SidebarItem> = selection.map { [$0] } ?? []
        #endif
        return currentNotes.filter { items.contains(.note($0.id)) }
    }

    /// Delete, or Keep for a note already marked; for every picked note when
    /// the row is one of several picked.
    @ViewBuilder private func deleteButton(_ note: LibraryNote) -> some View {
        let picked = selectedNotes
        if picked.count > 1, picked.contains(where: { $0.id == note.id }) {
            if picked.contains(where: { $0.deletionRequested == nil }) {
                Button("Delete \(picked.count) Notes", systemImage: "trash", role: .destructive) { delete(picked) }
            } else {
                Button("Keep \(picked.count) Notes", systemImage: "arrow.uturn.backward") {
                    for note in picked { model.keep(note.id) }
                }
            }
        } else if note.deletionRequested != nil {
            Button("Keep", systemImage: "arrow.uturn.backward") { model.keep(note.id) }
                .tint(.gray)
        } else {
            Button("Delete", systemImage: "trash", role: .destructive) { delete(note) }
        }
    }

    /// On the Recorder: marked, and deleted there at the next sync. Only here: asks, then goes.
    private func delete(_ note: LibraryNote) { delete([note]) }

    /// Notes on the Recorder are marked at once; those only here are asked about together.
    private func delete(_ notes: [LibraryNote]) {
        let pending = notes.filter { $0.deletionRequested == nil }
        for note in pending where note.onRecorder { model.markForDeletion(note.id) }
        confirmDelete = pending.filter { !$0.onRecorder }
    }

    var body: some View {
        NavigationSplitView {
            // Search and the sync footer are insets, not siblings: coming and
            // going during a sync they must not shift the list's scroll position.
            sidebarList
                .safeAreaInset(edge: .top, spacing: 0) {
                    if searching { searchField }
                }
                .safeAreaInset(edge: .bottom, spacing: 0) {
                    VStack(spacing: 0) { statusFooter }
                }
            .onChange(of: selection) { old, new in
                follow(new)
                guard case .screenshot = new else { screenshotReturn = nil; drawingOnScreenshot = false; return }
                if case .screenshot = old { return }
                screenshotReturn = old
            }
            .toolbar {
                ToolbarItem {
                    Button {
                        if searching { closeSearch() } else { searching = true; searchFocused = true }
                    } label: {
                        Label("Search", systemImage: "magnifyingglass")
                    }
                    .keyboardShortcut("f")
                    .help("Search notes")
                }
                #if os(iOS)
                // The Mac has Ideas › Settings (⌘,) instead.
                ToolbarItem {
                    Button { showSettings = true } label: { Label("Settings", systemImage: "gearshape") }
                }
                #endif
            }
            #if os(iOS)
            .sheet(isPresented: $showSettings) {
                NavigationStack {
                    IdeasSettings()
                        .navigationTitle("Settings")
                        .navigationBarTitleDisplayMode(.inline)
                        .toolbar {
                            ToolbarItem(placement: .confirmationAction) {
                                Button("Done") { showSettings = false }
                            }
                        }
                }
            }
            #endif
            .navigationTitle("Ideas")
            .navigationSplitViewColumnWidth(min: 200, ideal: 255, max: 360)
        } detail: {
            if let name = detailRecorder {
                let previewing = if case .screenshot = selection { true } else { false }
                ZStack {
                    recorderDetail(name)
                        .id(name)
                        .opacity(previewing ? 0 : 1)
                        .allowsHitTesting(!previewing)
                        .accessibilityHidden(previewing)
                        .toolbar {
                            // Only while it can be used, or shows a sync of this Recorder.
                            if !previewing, model.syncingRecorder == name || (canSyncNow && !model.busy) {
                                ToolbarSpacer(.flexible)
                                ToolbarItem {
                                    Button(action: syncNow) {
                                        if model.syncingRecorder == name {
                                            ProgressView().controlSize(.small)
                                        } else {
                                            Label("Sync Now", systemImage: "arrow.triangle.2.circlepath")
                                        }
                                    }
                                    .disabled(model.busy)
                                    .help(model.syncingRecorder == name ? "Syncing…"
                                          : "Sync now (⌘R). Syncing also runs by itself while the Recorder is awake.")
                                }
                            }
                        }
                    if case .screenshot(let file) = selection { screenshotPreview(file) }
                }
            } else if case .screenshot(let file) = selection {
                screenshotPreview(file)
            } else if case .note(let id) = selection, let note = model.notes.first(where: { $0.id == id }) {
                // Note info: a sheet floating over the note's right side, sliding in.
                noteDetail(note)
                    .id(note.id)
                    #if os(iOS)
                    // On iPhone and iPad the info is a sheet.
                    .sheet(isPresented: $showInspector) {
                        NavigationStack {
                            noteInspector(note)
                                .navigationTitle("Note Info")
                                .navigationBarTitleDisplayMode(.inline)
                                .toolbar {
                                    ToolbarItem(placement: .confirmationAction) {
                                        Button("Done") { showInspector = false }
                                    }
                                }
                        }
                        .presentationDetents([.medium, .large])
                    }
                    #else
                    .overlay(alignment: .trailing) {
                        if showInspector {
                            noteInspector(note)
                                .frame(width: 280)
                                .frame(maxHeight: .infinity, alignment: .top)
                                .clipShape(RoundedRectangle(cornerRadius: 16))
                                .overlay(RoundedRectangle(cornerRadius: 16).strokeBorder(.separator.opacity(0.5)))
                                .shadow(color: .black.opacity(0.15), radius: 24, x: -4, y: 8)
                                .padding(10)
                                .transition(.move(edge: .trailing).combined(with: .opacity))
                        }
                    }
                    .animation(.smooth(duration: 0.35), value: showInspector)
                    #endif
                .toolbar {
                    if model.reflectionAudio(for: note) != nil {
                        ToolbarItem {
                            // Plain like the other toolbar items; tinted only while it speaks.
                            let playing = model.playingReflection == note.id
                            let button = Button {
                                model.toggleReflection(note)
                            } label: {
                                Label(playing ? "Stop" : "Play", systemImage: playing ? "stop.fill" : "play.fill")
                                    .labelStyle(.iconOnly)
                            }
                            .help("A short spoken take on this note")
                            if playing {
                                button.buttonStyle(.borderedProminent).tint(ThisDevice.tint)
                            } else {
                                button
                            }
                        }
                    }
                    // Without the window title, items gather at the leading edge.
                    ToolbarSpacer(.flexible)
                    #if os(macOS)
                    ToolbarItem {
                        RouteSuggestionsBar(suggestions: model.routeSuggestions(for: note),
                                            sessions: { model.pickableSessions() },
                                            projects: { model.pickableProjects },
                                            transcribed: note.transcript != nil) { suggestion, startNew in
                            model.launch(suggestion, of: note, startNew: startNew)
                        }
                        .id(note.id)
                    }
                    ToolbarSpacer(.fixed)
                    #endif
                    ToolbarItem {
                        Button {
                            showInspector.toggle()
                        } label: {
                            Label("Note Info", systemImage: showInspector ? "info.circle.fill" : "info.circle")
                        }
                        .keyboardShortcut("i", modifiers: .command)
                        .help("Note info (⌘I)")
                    }
                }
            } else if currentNotes.isEmpty {
                ContentUnavailableView {
                    Label("Your ideas", systemImage: "waveform")
                } description: {
                    Text("Wake your Recorder and its notes sync here automatically over Wi‑Fi.")
                }
            } else if selectedNotes.count > 1 {
                let picked = selectedNotes
                ContentUnavailableView {
                    Label("\(picked.count) Notes", systemImage: "square.stack")
                } description: {
                    Text("Notes on the Recorder are deleted there at the next sync, then here.")
                } actions: {
                    if picked.contains(where: { $0.deletionRequested == nil }) {
                        Button("Mark for Deletion", role: .destructive) { delete(picked) }
                    } else {
                        Button("Keep") { for note in picked { model.keep(note.id) } }
                    }
                }
            } else {
                ContentUnavailableView("Select a note", systemImage: "note.text")
            }
        }
        .onAppear {
            discovery.start()
            presence.start()
            #if os(macOS)
            wired.start()
            #endif
            #if DEBUG
            // Screenshot audits: launch with -IdeasOpenNote 28 [-IdeasShowInfo YES].
            let number = UserDefaults.standard.integer(forKey: "IdeasOpenNote")
            if number > 0, let note = model.notes.first(where: { $0.number == number }) {
                selection = .note(note.id)
                showInspector = UserDefaults.standard.bool(forKey: "IdeasShowInfo")
            }
            // -IdeasOpenRecorder YES: the Recorder page.
            if UserDefaults.standard.bool(forKey: "IdeasOpenRecorder"), let current {
                selection = .recorder(current)
            }
            #endif
        }
        .onDisappear {
            discovery.stop()
            presence.stop()
            #if os(macOS)
            wired.stop()
            #endif
        }
        // Auto sync: each reachable Recorder in turn, as soon as it shows up and every minute
        // while it remains reachable over Wi‑Fi.
        // Also as soon as a deletion can travel over its paired link.
        .task {
            while !Task.isCancelled {
                if !model.busy, let target = schedule.next(syncTargets) {
                    await sync(target)
                    schedule.finished(target.recorder)
                    selectFirstNoteIfNeeded()
                }
                try? await Task.sleep(for: .seconds(1))
            }
        }
        // ⌘R (File ▸ Sync Now) syncs at once; otherwise syncing is automatic.
        .onReceive(NotificationCenter.default.publisher(for: .syncNow)) { _ in
            syncNow()
        }
        // A "Reflection ready" notification: show the note; Play also starts it.
        .onReceive(NotificationCenter.default.publisher(for: .reflectionAction)) { notification in
            guard let id = (notification.userInfo?["note"] as? String).flatMap(UUID.init(uuidString:)) else { return }
            selection = .note(id)
            if notification.userInfo?["play"] as? Bool == true { model.playReflection(id) }
        }
        // A suggested-action notification: show the note; its button also runs the action.
        .onReceive(NotificationCenter.default.publisher(for: .noteAction)) { notification in
            guard let id = (notification.userInfo?["note"] as? String).flatMap(UUID.init(uuidString:)) else { return }
            selection = .note(id)
            if let actionID = notification.userInfo?["action"] as? String,
               let match = model.action(actionID, for: id) {
                run(match.0, on: match.1)
            }
        }
        .onChange(of: automaticReflections) { _, on in
            if on { Task { await model.makeReflections() } }
        }
        .onChange(of: reflectionPerspective) {
            Task { await model.makeReflections() }
        }
        .sheet(item: $mapNote) { note in
            PlacesMapView(title: note.title, places: note.classification?.places ?? [])
        }
        .animation(.easeOut(duration: 0.2), value: model.notice)
        .alert("Rename Recorder", isPresented: Binding(get: { renaming != nil }, set: { if !$0 { renaming = nil } }),
               presenting: renaming) { recorder in
            TextField("Name", text: $newName, prompt: Text(recorder))
            Button("Rename") { model.rename(recorder, to: newName) }
            Button("Cancel", role: .cancel) {}
        } message: { recorder in
            Text("The name shows on this \(ThisDevice.name) only. The Recorder keeps announcing itself as “\(recorder)”. Leave the field empty to use that name.")
        }
        .sheet(item: $wifiSetupRequest, onDismiss: endWiFiSetup) { request in
            if let setup = wifiSetup {
                WiFiSetupSheet(setup: setup) { joined in
                    guard let joined, (try? RecorderAddress(joined)) != nil else { return }
                    Task { await model.sync(setup.recorderName, from: joined) }
                }
            } else {
                WiFiSetupWaitingView(name: model.book.name(of: request.id), message: presence.message)
                    .task(id: row(request.id)?.bluetoothID) {
                        guard !Task.isCancelled, wifiSetupRequest?.id == request.id,
                              let recorder = row(request.id) else { return }
                        openWiFiSetup(recorder)
                    }
            }
        }
    }

    /// Transfers and problems stay visible without interrupting with an alert.
    @ViewBuilder private var statusFooter: some View {
        if let transfer = model.fileTransfer,
           transfer.noteID.map({ selection != .note($0) }) ?? true {
            VStack(spacing: 0) {
                Divider()
                downloadIndicator(transfer)
                    .padding(10)
            }
            .background {
                Rectangle().fill(.background)
                    .ignoresSafeArea(edges: .bottom)
            }
        }
        if let notice = model.notice {
            HStack(alignment: .top, spacing: 8) {
                Image(systemName: "checkmark.circle.fill").foregroundStyle(.green)
                VStack(alignment: .leading, spacing: 4) {
                    Text(notice.message)
                    if let detail = notice.detail {
                        Text(detail)
                            .foregroundStyle(.secondary)
                            .lineLimit(4)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    if let target = notice.target, let name = notice.targetName {
                        Button("Open \(name)") { openURL(target) }
                            .buttonStyle(.borderless)
                    }
                }
                Spacer(minLength: 0)
                Button {
                    model.dismissNotice()
                } label: {
                    Image(systemName: "xmark")
                }
                .buttonStyle(.plain).foregroundStyle(.secondary)
                .help("Dismiss")
            }
                .font(.caption)
                .padding(10)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 10))
                .padding(.horizontal, 10).padding(.bottom, 10)
                .transition(.opacity)
        }
        if let message = model.errorMessage {
            HStack(alignment: .top, spacing: 8) {
                Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(.orange)
                // Bounded, not fixedSize: an unbounded height here raised the window's
                // minimum height past the window, pushing both panes under the toolbar.
                Text(message).lineLimit(5)
                Spacer(minLength: 0)
                Button {
                    model.errorMessage = nil
                } label: {
                    Image(systemName: "xmark")
                }
                .buttonStyle(.plain).foregroundStyle(.secondary)
                .help("Dismiss")
            }
            .font(.caption)
            .padding(10)
            .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 10))
            .padding(.horizontal, 10).padding(.bottom, 10)
        }
    }

    private func downloadIndicator(_ transfer: NotesModel.FileTransfer) -> some View {
        // One line: what is downloading, with its size trailing. The size
        // never truncates; it shortens to fit, and the label gives way last.
        ProgressView(value: transfer.progress.fraction) {
            HStack(spacing: 8) {
                Text(transfer.label).lineLimit(1).truncationMode(.middle)
                Spacer(minLength: 0)
                ViewThatFits(in: .horizontal) {
                    ForEach(downloadSizes(transfer.progress), id: \.self) { Text($0).fixedSize() }
                }
                .monospacedDigit()
                .foregroundStyle(.secondary)
            }
        }
        .font(.caption)
    }

    /// The size from longest to shortest: received of total, received, percent.
    private func downloadSizes(_ progress: FileDownloadProgress) -> [String] {
        let received = progress.received.formatted(.byteCount(style: .file))
        guard let total = progress.total, let fraction = progress.fraction else {
            return progress.received > 0 ? [received] : []
        }
        return ["\(received) of \(total.formatted(.byteCount(style: .file)))", received,
                fraction.formatted(.percent.precision(.fractionLength(0)))]
    }

    private var searchField: some View {
        HStack(spacing: 6) {
            Image(systemName: "magnifyingglass").foregroundStyle(.secondary)
            TextField("Search notes", text: $query)
                .textFieldStyle(.plain)
                .focused($searchFocused)
                .onKeyPress(.escape) {
                    closeSearch()
                    return .handled
                }
            if !query.isEmpty {
                Button { query = "" } label: { Image(systemName: "xmark.circle.fill") }
                    .buttonStyle(.plain).foregroundStyle(.secondary)
                    .help("Clear")
            }
        }
        .padding(.horizontal, 10).padding(.vertical, 6)
        .background(.quaternary, in: Capsule())
        .padding(.horizontal, 10).padding(.bottom, 6)
        .onChange(of: searchFocused) { _, focused in
            if !focused && query.isEmpty { searching = false }
        }
    }

    private func closeSearch() {
        query = ""
        searching = false
        searchFocused = false
    }

    private func screenshotTitle(_ info: ScreenshotInfo) -> String {
        info.title { number in
            currentNotes.first { $0.number == number && $0.onRecorder }?.title
        }
    }

    /// When it was taken: from the name, else when the file arrived on the Mac.
    private func screenshotDate(_ file: URL, _ info: ScreenshotInfo) -> Date? {
        info.captured ?? (try? file.resourceValues(forKeys: [.creationDateKey]).creationDate)
    }

    private func screenshotPreview(_ file: URL) -> some View {
        screenshotDetail(file)
            .background {
                // Escape leaves the screenshot too (search keeps Escape while open).
                if let back = screenshotReturn, !searching {
                    Button("Close Screenshot") { selection = back }
                        .keyboardShortcut(.cancelAction)
                        .hidden()
                }
            }
            .toolbar {
                if let back = screenshotReturn {
                    ToolbarItem(placement: .navigation) {
                        Button {
                            selection = back
                        } label: {
                            Label("Back", systemImage: "chevron.backward")
                        }
                        .keyboardShortcut("[", modifiers: .command)
                        .help("Back (⌘[ or Esc)")
                    }
                }
                #if os(macOS)
                // Drawing tools sit trailing, like Info and Sync elsewhere.
                ToolbarSpacer(.flexible)
                ToolbarItemGroup(placement: .primaryAction) {
                    if screenshotMarkup.hasMarks || screenshotMarkup.canUndo {
                        Button("Undo", systemImage: "arrow.uturn.backward") { screenshotMarkup.undo() }
                            .keyboardShortcut("z", modifiers: .command)
                            .disabled(!screenshotMarkup.canUndo)
                            .help("Undo the last stroke (⌘Z)")
                        Button("Clear", systemImage: "trash") { screenshotMarkup.clear() }
                            .disabled(!screenshotMarkup.hasMarks)
                            .help("Remove all drawing from this screenshot")
                    }
                    Toggle(isOn: $drawingOnScreenshot) {
                        Label("Draw", systemImage: "pencil.tip")
                    }
                    .keyboardShortcut("d", modifiers: .command)
                    .help(drawingOnScreenshot ? "Stop drawing (⌘D)"
                          : "Draw on the screenshot (⌘D) · hold ⌘ while dragging for a straight line, ⇧ for horizontal or vertical")
                }
                #endif
            }
    }

    private func screenshotDetail(_ file: URL) -> some View {
        VStack(spacing: 16) {
            // The e‑paper capture scaled up crisply, with any drawing on top;
            // the border hugs the image in the capture's own proportions.
            ScreenshotCanvas(model: screenshotMarkup, drawing: drawingOnScreenshot)
                .border(.separator)
                .frame(maxWidth: 400, maxHeight: 400)
                .screenshotDrag(enabled: !drawingOnScreenshot) { ScreenshotExport(of: file) }
                .help(drawingOnScreenshot ? "Drag to draw · ⌘-drag for a straight line" : "Drag to export")
            let info = ScreenshotInfo(fileName: file.lastPathComponent)
            VStack(spacing: 4) {
                Text(screenshotTitle(info)).font(.headline)
                if let date = screenshotDate(file, info) {
                    Text(date, format: .dateTime.weekday(.wide).month(.abbreviated).day().hour().minute())
                        .foregroundStyle(.secondary)
                }
            }
            HStack {
                Text(file.lastPathComponent).font(.caption).foregroundStyle(.tertiary)
                if Platform.canReveal { Button("Show in Finder") { Platform.reveal(file) } }
            }
        }
        .padding(32)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        // ← and → step through the screenshots in the Recorder page's order.
        .focusable()
        .focusEffectDisabled()
        .focused($screenshotFocused)
        .onAppear { screenshotFocused = true }
        .onKeyPress(.leftArrow) { stepScreenshot(from: file, by: -1) }
        .onKeyPress(.rightArrow) { stepScreenshot(from: file, by: 1) }
        .task(id: file) { screenshotMarkup.load(file) }
    }

    private func stepScreenshot(from file: URL, by offset: Int) -> KeyPress.Result {
        let files = model.owner(ofScreenshot: file).flatMap { model.screenshots[$0] } ?? []
        guard files.count > 1, let index = files.firstIndex(of: file) else { return .ignored }
        selection = .screenshot(files[(index + offset + files.count) % files.count])
        return .handled
    }

    private func run(_ action: NoteAction, on note: LibraryNote) {
        if case .map = action.kind {
            mapNote = note
        } else {
            Task { await model.perform(action, on: note, openURL: openURL) }
        }
    }

    /// Whether a system voice speaks the language ("de" for "de-DE").
    private func languageMatches(_ voice: ReflectionVoice) -> (String) -> Bool {
        { language in
            AVSpeechSynthesisVoice(identifier: voice.id)?.language.lowercased().hasPrefix(language.lowercased()) == true
        }
    }

    private func voiceButton(_ voice: ReflectionVoice, note: LibraryNote, reflection: NoteReflection) -> some View {
        let isDefault = voice.id == ReflectionSpeech.preferredVoiceID(for: reflection.language)
        let title = isDefault ? "\(voice.name) (Default)" : voice.name
        return Button {
            Task { await model.revoice(note.id, voice: voice) }
        } label: {
            if voice.id == reflection.voiceID {
                Label(title, systemImage: "checkmark")
            } else {
                Text(title)
            }
        }
    }

    /// The reflection's voice; another one speaks it again at once.
    private func reflectionVoiceMenu(_ note: LibraryNote, reflection: NoteReflection) -> some View {
        Menu {
            let voices = ReflectionSpeech.choices(for: reflection.language)
            if voices.isEmpty {
                Text("No Premium voice installed")
            } else if !voices.contains(where: { $0.engine == .system && reflection.language.map(languageMatches($0)) == true }) {
                Text("No Premium voice for this language yet")
            }
            let system = voices.filter { $0.engine == .system }
            ForEach(system) { voiceButton($0, note: note, reflection: reflection) }
            #if os(macOS)
            let addOn = voices.filter { $0.engine == .addOn }
            if !addOn.isEmpty {
                Section("Add-on") {
                    ForEach(addOn) { voiceButton($0, note: note, reflection: reflection) }
                }
            }
            Divider()
            Button("Get More Voices…") {
                if let url = URL(string: "x-apple.systempreferences:com.apple.preference.universalaccess?SpokenContent") {
                    NSWorkspace.shared.open(url)
                }
            }
            #endif
        } label: {
            if model.revoicing == note.id {
                ProgressView().controlSize(.small)
            } else {
                Label(reflection.voiceName ?? "Voice", systemImage: "person.wave.2")
            }
        }
        .menuStyle(.button)
        .fixedSize()
        .disabled(model.revoicing != nil)
        .help("The voice you choose becomes the default for future reflections in this language")
    }

    private func noteInspector(_ note: LibraryNote) -> some View {
        NoteInspector(note: note, audio: model.localAudio(for: note),
                      playingAudio: model.playing == note.id,
                      toggleAudio: { if let audio = model.localAudio(for: note) { model.togglePlayback(note, url: audio) } },
                      downloadAudio: {
                          guard let owner = model.owner(of: note),
                                let address = row(owner)?.address ?? model.book[owner]?.address else { return }
                          Task { await model.download(note, from: address) }
                      },
                      downloadProgress: model.fileTransfer.flatMap { $0.noteID == note.id ? $0.progress.fraction ?? 0 : nil },
                      canDownload: !model.busy,
                      makingInsights: model.insightsInProgress == note.id,
                      remakeInsights: { model.remakeInsights(for: note.id) },
                      reflectionAudio: model.reflectionAudio(for: note),
                      makingReflection: model.reflectionInProgress == note.id,
                      playingReflection: model.playingReflection == note.id,
                      toggleReflection: { model.toggleReflection(note) },
                      remakeReflection: { model.remakeReflection(for: note.id) },
                      voiceMenu: note.reflection.map { AnyView(reflectionVoiceMenu(note, reflection: $0)) },
                      classifying: model.classificationInProgress == note.id,
                      reclassify: { model.reclassify(note.id) },
                      runAction: { run($0, on: note) },
                      routeSection: routeSection(for: note),
                      recorderName: model.owner(of: note).map { model.book.name(of: $0) },
                      allNotes: currentNotes)
    }

    private func routeHint(_ note: LibraryNote) -> AnyView? {
        #if os(macOS)
        guard let route = note.shownRoute(threshold: routingThreshold) else { return nil }
        return AnyView(RouteHintButton(route: route) { model.launchRoute(of: note) })
        #else
        return nil
        #endif
    }

    private var routing: (card: (Int) -> AnyView, settings: (Binding<Bool>) -> AnyView)? {
        #if os(macOS)
        ({ AnyView(RoutingCard(model: model, matched: $0)) }, { AnyView(RoutingSettingsView(model: model, isOpen: $0)) })
        #else
        nil
        #endif
    }

    /// Where the note goes as AI work; nothing on iPhone, which has no projects.
    private func routeSection(for note: LibraryNote) -> AnyView? {
        #if os(macOS)
        guard let transcript = note.transcript, let route = note.route,
              route.source == NoteInsights.fingerprint(transcript) else { return nil }
        return AnyView(RouteSection(route: route, shown: note.shownRoute(threshold: routingThreshold) != nil,
                                    projects: model.routingIndex?.projects ?? [],
                                    launch: { model.launchRoute(of: note, startNew: $0) },
                                    correct: { model.correctRoute(note.id, to: $0) },
                                    reroute: { model.rerouteNote(note.id) }))
        #else
        return nil
        #endif
    }

    /// The Mac opens the newest note; on iPhone the list stays in front.
    private func selectFirstNoteIfNeeded() {
        #if os(macOS)
        if selection == nil, selectedNotes.count < 2, let first = currentNotes.first { selection = .note(first.id) }
        #endif
    }

    private func noteDetail(_ note: LibraryNote) -> some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 18) {
                // Top-aligned: the title shares the visual's top edge, in line
                // with the sidebar's first row.
                HStack(alignment: .top, spacing: 20) {
                    VStack(alignment: .leading, spacing: 8) {
                        Group {
                            if let title = note.recorderTitle {
                                Text(title)
                            } else {
                                Text("Note \(note.number)")
                            }
                        }
                        .font(.largeTitle.bold())
                        // When, and what kind of note it is; its actions are in the info sheet.
                        HStack(spacing: 10) {
                            if let date = note.created {
                                Text(date, format: .dateTime.weekday(.wide).month(.wide).day().year().hour().minute())
                            }
                            if let language = note.translatedFrom {
                                // The badge and what it means; a click compares with the original.
                                Button {
                                    showPlainTranscript.toggle()
                                } label: {
                                    HStack(spacing: 5) {
                                        LanguageBadge(code: language)
                                        Text(showPlainTranscript ? "Show Translation" : "Show Original")
                                    }
                                }
                                .buttonStyle(.plain)
                                .help("Spoken in \(LanguageBadge.name(language)) and translated by the Recorder")
                            }
                            if !note.actions.isEmpty, let category = note.classification?.category {
                                let local = note.classification?.fromRecorder != true
                                Label(category.title, systemImage: category.systemImage)
                                    .foregroundStyle(local ? AnyShapeStyle(ThisDevice.tint) : AnyShapeStyle(.secondary))
                                    .help(local ? "Sorted on this \(ThisDevice.name); not on the Recorder"
                                                : "Sorted by the Recorder")
                            }
                        }
                        .foregroundStyle(.secondary)
                        if note.deletionRequested != nil {
                            HStack(spacing: 10) {
                                Label("Deleted from the Recorder at the next sync", systemImage: "trash")
                                    .foregroundStyle(.secondary)
                                Button("Keep") { model.keep(note.id) }
                            }
                            .font(.callout)
                        }
                        if !note.onRecorder {
                            LocalOnlyLabel(detail: "the Recorder no longer has this note")
                        }
                    }
                    Spacer(minLength: 0)
                    // The note's visual as the Inspector's Topic style shows it.
                    if let visual = NoteInspector.visual(for: note, styleID: headerTopicStyle, text: headerTopicText) {
                        Image(decorative: visual, scale: 1)
                            .interpolation(.none)
                            .resizable()
                            .frame(width: 100, height: 100)
                            .clipShape(RoundedRectangle(cornerRadius: 8))
                            .overlay(RoundedRectangle(cornerRadius: 8).strokeBorder(
                                note.hasLocalInsights ? AnyShapeStyle(ThisDevice.tint) : AnyShapeStyle(.secondary.opacity(0.3)),
                                lineWidth: note.hasLocalInsights ? 2 : 1))
                            .overlay(alignment: .bottomTrailing) {
                                if note.hasLocalInsights {
                                    Image(systemName: ThisDevice.symbol)
                                        .font(.caption2.weight(.semibold))
                                        .foregroundStyle(.white)
                                        .padding(4)
                                        .background(Circle().fill(ThisDevice.tint))
                                        .offset(x: 6, y: 6)
                                        .help("Drawn from insights made on this \(ThisDevice.name)")
                                }
                            }
                            .onDrag {
                                MindMapImage.dragProvider(for: visual, noteNumber: note.number,
                                                          name: "note-\(headerTopicStyle)-\(note.number)")
                            }
                            .help("Drag to export PNG")
                    }
                }
                Divider()
                Group {
                if let transcript = note.transcript, !transcript.isEmpty {
                    if let formatted = note.formattedTranscript {
                        if showPlainTranscript {
                            Text(transcript).font(.body).textSelection(.enabled).lineSpacing(5)
                        } else {
                            MarkdownText(markdown: formatted)
                        }
                    } else {
                        Text(transcript).font(.body).textSelection(.enabled).lineSpacing(5)
                    }
                } else if model.transcriptionInProgress == note.id {
                    Label("Transcribing on this \(ThisDevice.name)…", systemImage: ThisDevice.symbol)
                        .foregroundStyle(ThisDevice.tint)
                } else {
                    Text("No transcript available.").foregroundStyle(.secondary)
                }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .localOnly(note.transcribedHere == true && note.transcript != nil,
                           detail: note.onRecorder ? "transcribed here; a Wi‑Fi sync replaces it with the Recorder’s"
                                                   : "transcribed here")
            }
            .frame(maxWidth: 660, alignment: .leading)
            .padding(.horizontal, 32).padding(.bottom, 32)
            .padding(.top, DetailLayout.titleTop)
            .frame(maxWidth: .infinity, alignment: .center)
        }
        // A replacement transcript should not inherit the old document's offset.
        .id(note.transcript.map { $0 + (note.markdown ?? "") })
    }

    private func recorderDetail(_ name: String) -> some View {
        let row = row(name)
        let address = row?.address
        let known = model.book[name]
        let notes = model.notes(of: name)
        return RecorderDetailView(
            name: model.book.name(of: name),
            announcedName: name,
            rename: { model.rename(name, to: $0) },
            status: row.map { subtitle(for: $0) } ?? "Asleep",
            online: address != nil,
            hasSynced: known?.lastSynced != nil,
            syncProblem: model.syncingRecorder == name ? nil : model.syncProblems[name],
            device: known?.device,
            deviceRead: known?.deviceRead,
            wifiReading: model.wifiReading(for: name, at: address),
            noteCount: notes.filter(\.onRecorder).count,
            screenshots: model.screenshots[name] ?? [],
            screenshotTitle: { screenshotTitle(ScreenshotInfo(fileName: $0.lastPathComponent)) },
            openScreenshot: { file in
                screenshotReturn = .recorder(name)
                selection = .screenshot(file)
            },
            nearby: row?.bluetoothID != nil,
            setUpWiFi: { wifiSetupRequest = WiFiSetupRequest(id: name) },
            saveWiFi: address.map { address in
                { ssid, password in await model.saveWiFi(ssid: ssid, password: password, on: name, at: address) }
            },
            removeWiFi: address.map { address in
                { ssid in Task { await model.removeWiFi(ssid: ssid, on: name, at: address) } }
            },
            saveAPIKey: address.map { address in
                { key in await model.saveOpenAIKey(key, on: name, at: address) }
            },
            removeAPIKey: address.map { address in
                { Task { await model.removeOpenAIKey(on: name, at: address) } }
            },
            checkAPIKey: address.map { address in
                { await model.checkOpenAIKey(on: name, at: address) }
            },
            setRadioStation: address.map { address in
                { station in Task { await model.setRadioStation(station, on: name, at: address) } }
            },
            notes: notes,
            audio: Dictionary(uniqueKeysWithValues: notes.compactMap { note in
                model.localAudio(for: note).map { (note.id, $0) }
            }),
            spokenReflectionIDs: Set(notes.compactMap { note in
                model.reflectionAudio(for: note) == nil ? nil : note.id
            }),
            routing: routing
        )
        .task(id: address) {
            await model.refreshDevice(name, from: address)
        }
    }

    private func openWiFiSetup(_ recorder: RecorderRow) {
        guard let id = recorder.bluetoothID else { return }
        let setup = presence.wifiSetup(for: id, name: recorder.id)
        wifiSetup = setup
        #if os(macOS)
        // On the cable, the Recorder opens Connect by itself; macOS then pairs.
        if !wired.ports.isEmpty { Task { await openConnect(for: setup) } }
        #endif
    }

    private func endWiFiSetup() {
        wifiSetup = nil
        presence.endWiFiSetup()
        #if os(macOS)
        wired.done()
        #endif
    }

    #if os(macOS)
    private func openConnect(for setup: RecorderWiFiSetup) async {
        let byHand = "Hold both buttons on the Recorder for 3 seconds instead."
        switch await wired.connect(to: setup.recorderName) {
        case .open(let name) where name != setup.recorderName:
            wired.done()
            setup.cableProblem = "“\(name)” is on the cable, not this Recorder. \(byHand)"
        case .open, .done:
            // The sheet may have been closed while the Recorder answered.
            if wifiSetup !== setup { wired.done() }
        case .busy: setup.cableProblem = "The Recorder is busy. Finish the recording or playback, then try again."
        case .silent: setup.cableProblem = "The Recorder didn’t answer over the cable; its firmware may be too old. \(byHand)"
        case .gone: setup.cableProblem = "The Recorder left the cable; it may have restarted. Wait a moment, then try again. If it happens again, hold both buttons on it for 3 seconds instead."
        case .unavailable: setup.cableProblem = "Another program uses the cable. \(byHand)"
        }
    }
    #endif

    /// On the cable and not set up yet: one click opens Connect and starts pairing.
    private func canConnect(_ recorder: RecorderRow) -> Bool {
        #if os(macOS)
        !wired.ports.isEmpty && recorder.bluetoothID != nil && (!recorder.paired || recorder.address == nil)
        #else
        false
        #endif
    }

    /// Connection state, then when notes last synced: "Ready to sync · Synced 10:34".
    /// `compact` (the sidebar) leaves the sync's step to the progress below.
    private func subtitle(for recorder: RecorderRow, compact: Bool = false) -> String {
        let syncing = model.syncingRecorder == recorder.id
        let lastSynced = model.book[recorder.id]?.lastSynced
        if recorder.asleep, !syncing {
            return lastSynced.map {
                "Asleep · Synced \($0.formatted(date: Calendar.current.isDateInToday($0) ? .omitted : .abbreviated, time: .shortened))"
            } ?? "Asleep"
        }
        if syncing {
            if compact { return "Syncing" }
            return model.syncProgress.map { "Syncing \u{00B7} \($0)" } ?? "Syncing…"
        }
        if let problem = model.syncProblems[recorder.id] { return problem.title }
        let state = recorder.address != nil ? "Ready to sync" : "Nearby · Wi-Fi needed to sync"
        guard let synced = lastSynced else { return state }
        let count = model.pendingDeletions(of: recorder.id)
        if recorder.address != nil, count > 0, !recorder.paired {
            if compact { return "Deletion waits for Bluetooth" }
            return "\(state) · \(count) \(count == 1 ? "deletion waits" : "deletions wait") for Bluetooth pairing"
        }
        let today = Calendar.current.isDateInToday(synced)
        return "\(state) · Synced \(synced.formatted(date: today ? .omitted : .abbreviated, time: .shortened))"
    }

    private var syncTargets: [SyncSchedule.Target] {
        rows.compactMap { row in
            row.address.map { .init(recorder: row.id, address: $0, canDelete: canDelete(on: row)) }
        }
    }

    private func sync(_ target: SyncSchedule.Target, quiet: Bool = true) async {
        let link = row(target.recorder).flatMap { deletionLink(for: $0) }
        await model.sync(target.recorder, from: target.address, quiet: quiet, link: link)
    }

    /// A known address is worth a try on networks that block discovery.
    private var manualSyncAddress: String? {
        guard let current else { return nil }
        return row(current)?.address ?? model.book[current]?.address
    }

    private var canSyncNow: Bool { manualSyncAddress != nil }

    private func syncNow() {
        guard !model.busy, let current, let address = manualSyncAddress else { return }
        Task {
            await sync(.init(recorder: current, address: address), quiet: false)
            selectFirstNoteIfNeeded()
        }
    }

    private func startRenaming(_ recorder: String) {
        newName = model.book[recorder]?.alias ?? ""
        renaming = recorder
    }
}

extension Notification.Name {
    static let syncNow = Notification.Name("IdeasSyncNow")
}

/// Details about one note, beside its transcript.
/// A sidebar label whose icon centres on all of its lines, not the first one.
private struct CenteredIconLabelStyle: LabelStyle {
    func makeBody(configuration: Configuration) -> some View {
        HStack(alignment: .center, spacing: 6) {
            configuration.icon
            configuration.title
        }
    }
}

/// The language a translated note was spoken in: "JP", as on the Recorder.
struct LanguageBadge: View {
    let code: String

    /// The same signs as `languageSign` in the firmware: the country's code where hardly anyone knows the language's.
    private static let signs = ["ja": "JP", "ko": "KR", "zh": "CN", "cs": "CZ", "da": "DK", "el": "GR", "sv": "SE", "uk": "UA",
                                "vi": "VN", "he": "IL", "fa": "IR", "hi": "IN", "et": "EE", "sl": "SI", "nb": "NO", "nn": "NO"]
    static func name(_ code: String) -> String { Locale.current.localizedString(forLanguageCode: code) ?? code.uppercased() }

    var body: some View {
        Text(Self.signs[code] ?? code.uppercased())
            .font(.caption2.weight(.semibold))
            .padding(.horizontal, 4).padding(.vertical, 1)
            .background(.quaternary, in: RoundedRectangle(cornerRadius: 4))
            .fixedSize()
            .accessibilityLabel("Spoken in \(Self.name(code)), translated")
            .help("Spoken in \(Self.name(code)), translated")
    }
}

private struct ReminderDestinationRow: View {
    let listName: String?
    @Environment(\.scenePhase) private var scenePhase
    @State private var destination: String?
    @State private var status: EKAuthorizationStatus?
    @State private var requesting = false
    @State private var accessError: String?

    var body: some View {
        LabeledContent("Reminders List") {
            if let name = destination ?? listName {
                Text(name).foregroundStyle(.secondary)
            } else if let accessError {
                Text(accessError).foregroundStyle(.secondary)
            } else if requesting || status == nil {
                ProgressView().controlSize(.small)
            } else if status == .denied || status == .restricted {
                Text("Access off").foregroundStyle(.secondary)
            } else if status == .fullAccess {
                Text("No default list").foregroundStyle(.secondary)
            } else {
                Button("Show List…") {
                    requesting = true
                    Task {
                        do {
                            try await NoteActionRunner.requestReminderAccess()
                        } catch NoteActionRunner.ActionError.remindersDenied {
                            // The refreshed system status explains why the name is hidden.
                        } catch {
                            accessError = error.localizedDescription
                        }
                        refresh()
                        requesting = false
                    }
                }
            }
        }
        .task(id: listName) { refresh() }
        .onChange(of: scenePhase) { _, phase in if phase == .active { refresh() } }
        .onReceive(NotificationCenter.default.publisher(for: .EKEventStoreChanged)) { _ in refresh() }
    }

    private func refresh() {
        status = EKEventStore.authorizationStatus(for: .reminder)
        destination = NoteActionRunner.reminderDestinationName(for: listName)
    }
}

/// Rendered Topic visuals, reused while a note's insights and title stay the
/// same: one takes up to 60 ms, and the inspector's body runs several times
/// as it opens.
@MainActor private enum TopicPreviewCache {
    private struct Entry {
        let insights: NoteInsights
        let title: String
        let image: CGImage?
    }
    private static var entries: [String: Entry] = [:]

    static func image(for note: LibraryNote, insights: NoteInsights, style: VisualVariant,
                      amount: VisualRubric.TextAmount) -> CGImage? {
        let key = "\(note.id)|\(style.id)|\(amount)"
        if let entry = entries[key], entry.insights == insights, entry.title == note.title { return entry.image }
        let image = VisualLabRenderer.render(VisualSemantics.fromInsights(insights), title: note.title,
                                             rubric: style.with(amount).rubric)
        if entries.count > 300 { entries.removeAll() }
        entries[key] = Entry(insights: insights, title: note.title, image: image)
        return image
    }
}

private struct NoteInspector: View {
    let note: LibraryNote
    let audio: URL?
    var playingAudio = false
    var toggleAudio: () -> Void = {}
    var downloadAudio: () -> Void = {}
    /// While this note's audio downloads: how far, 0 when unknown.
    var downloadProgress: Double? = nil
    var canDownload = true
    var makingInsights = false
    var remakeInsights: () -> Void = {}
    var reflectionAudio: URL? = nil
    var makingReflection = false
    var playingReflection = false
    var toggleReflection: () -> Void = {}
    var remakeReflection: () -> Void = {}
    /// Picks the voice that speaks this note's reflection.
    var voiceMenu: AnyView? = nil
    var classifying = false
    var reclassify: () -> Void = {}
    var runAction: (NoteAction) -> Void = { _ in }
    /// The Mac's Route section, after the Action section.
    var routeSection: AnyView? = nil
    /// Every recording, so the Visual Lab can page through them.
    /// The name given to the Recorder it came from.
    var recorderName: String? = nil
    var allNotes: [LibraryNote] = []
    /// The Recorder's Topic styles and text options, previewed on this Mac.
    @AppStorage("ideas.inspectorTopicStyle") private var topicStyle = VisualVariant.favorites[0].id
    @AppStorage("ideas.inspectorTopicText") private var topicText = TopicText.standard.rawValue
    @AppStorage("ideas.inspectorShowAllStyles") private var showAllStyles = false
    @State private var showingVisualLab = false

    /// The Recorder's Topic "Text" setting.
    enum TopicText: String, CaseIterable, Identifiable {
        case off, title, few
        /// The title and a few of its ideas, as on the Recorder (`Settings::topicText`).
        static let standard = few
        var id: String { rawValue }
        var label: String {
            switch self {
            case .off: "Off"
            case .title: "Title"
            case .few: "Few"
            }
        }
        var amount: VisualRubric.TextAmount {
            switch self {
            case .off: .none
            case .title: .core
            case .few: .coreAndFew
            }
        }
    }

    private var selectedTopicText: TopicText { TopicText(rawValue: topicText) ?? .standard }

    private var selectedTopicStyle: VisualVariant {
        VisualVariant.favorites.first { $0.id == topicStyle } ?? VisualVariant.favorites[0]
    }

    private func visualPreview(_ style: VisualVariant) -> CGImage? {
        guard let insights = note.insights else { return nil }
        return TopicPreviewCache.image(for: note, insights: insights, style: style, amount: selectedTopicText.amount)
    }

    /// A note's visual in a stored Topic style and text option.
    static func visual(for note: LibraryNote, styleID: String, text: String) -> CGImage? {
        guard let insights = note.insights else { return nil }
        let style = VisualVariant.favorites.first { $0.id == styleID } ?? VisualVariant.favorites[0]
        let amount = (TopicText(rawValue: text) ?? .standard).amount
        return TopicPreviewCache.image(for: note, insights: insights, style: style, amount: amount)
    }

    private func topicTile(_ style: VisualVariant, side: CGFloat) -> some View {
        Button {
            topicStyle = style.id
        } label: {
            VStack(alignment: .leading, spacing: 4) {
                if let image = visualPreview(style) {
                    Image(decorative: image, scale: 1)
                        .interpolation(.none)
                        .resizable()
                        .frame(width: side, height: side)
                        .border(showAllStyles && style.id == selectedTopicStyle.id
                                    ? Color.accentColor : Color.secondary.opacity(0.35),
                                width: showAllStyles && style.id == selectedTopicStyle.id ? 2 : 1)
                        .onDrag {
                            MindMapImage.dragProvider(for: image, noteNumber: note.number,
                                                      name: "note-\(style.id)-\(note.number)")
                        }
                }
                Text(style.name).font(.caption).lineLimit(1)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help("\(style.direction) · drag to export PNG")
    }

    /// The recording's length, read from the audio on this Mac.
    private var durationSeconds: Double? {
        guard let audio, let file = try? AVAudioFile(forReading: audio),
              file.processingFormat.sampleRate > 0 else { return nil }
        return Double(file.length) / file.processingFormat.sampleRate
    }

    /// What the note was sorted as, and what was pulled out for its actions.
    @ViewBuilder private var categorySection: some View {
        if let classification = note.classification {
            Section {
                Group {
                LabeledContent("Category") {
                    Label(classification.category.title, systemImage: classification.category.systemImage)
                }
                ForEach(Array(payloadLines(classification).enumerated()), id: \.offset) { _, line in
                    Text(line)
                        .font(.callout).foregroundStyle(.secondary)
                        .textSelection(.enabled)
                        .fixedSize(horizontal: false, vertical: true)
                }
                // Copying stays in the sidebar's context menu; here only actions that go somewhere.
                let actions = note.actions.filter { if case .copy = $0.kind { false } else { true } }
                if let primary = actions.first(where: { $0.role == .primary }) {
                    if case .reminders(let name, _) = primary.kind { ReminderDestinationRow(listName: name) }
                    Button(primary.title, systemImage: primary.systemImage) { runAction(primary) }
                        .buttonStyle(.borderedProminent)
                        .frame(maxWidth: .infinity, alignment: .leading)
                }
                ForEach(actions.filter { $0.role != .primary }) { action in
                    if case .reminders(let name, _) = action.kind { ReminderDestinationRow(listName: name) }
                    Button(action.title, systemImage: action.systemImage) { runAction(action) }
                }
                if classification.fromRecorder != true {
                    HStack {
                        Spacer()
                        Button("Reclassify", action: reclassify)
                            .disabled(classifying || !NoteClassifier.isAvailable)
                    }
                }
                }.localOnlyRows(classification.fromRecorder != true)
            } header: {
                LocalSectionHeader(title: "Action", isLocal: classification.fromRecorder != true)
            } footer: {
                if classification.fromRecorder == true {
                    Text("Sorted by the Recorder with its insights (\(classification.madeBy)).")
                        .font(.caption).foregroundStyle(.secondary)
                } else {
                    LocalOnlyLabel(detail: "sorted with Apple’s on-device model")
                }
            }
        } else if classifying {
            Section("Action") {
                LabeledContent("Category") { ProgressView().controlSize(.small) }
            }
        }
    }

    private func payloadLines(_ classification: NoteClassification) -> [String] {
        var lines: [String] = []
        lines += classification.groceries.map { "• \($0.line)" }
        lines += classification.tasks.map { "☐ \($0.line)" }
        lines += classification.places.enumerated().map { "\($0.offset + 1). \($0.element.name)" }
        if let writing = classification.writing {
            lines.append("\(writing.kind.capitalized): \(writing.title)")
            if !writing.audience.isEmpty { lines.append("For \(writing.audience)") }
            lines += writing.keyPoints.map { "• \($0)" }
        }
        if let meeting = classification.meeting {
            lines.append(meeting.topic + (meeting.when.isEmpty ? "" : " · \(meeting.when)"))
            if !meeting.attendees.isEmpty { lines.append("With \(meeting.attendees.joined(separator: ", "))") }
            lines += meeting.agenda.map { "• \($0)" }
            lines += meeting.questions.map { "? \($0)" }
        }
        return lines
    }

    /// The note's spoken reflection: its parts, playback and Regenerate.
    @ViewBuilder private var reflectionSection: some View {
        if let reflection = note.reflection {
            Section {
                Group {
                Text(reflection.gist)
                    .textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)
                Text(reflection.intent)
                    .font(.callout).foregroundStyle(.secondary)
                    .textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)
                if !reflection.nextSteps.isEmpty {
                    VStack(alignment: .leading, spacing: 6) {
                        Text("Next steps")
                        ForEach(Array(reflection.nextSteps.enumerated()), id: \.offset) { _, step in
                            Text("• \(step)")
                                .font(.callout).foregroundStyle(.secondary)
                                .textSelection(.enabled)
                                .fixedSize(horizontal: false, vertical: true)
                        }
                    }
                }
                if let question = reflection.question {
                    Text(question)
                        .font(.callout.italic()).foregroundStyle(.secondary)
                        .textSelection(.enabled)
                        .fixedSize(horizontal: false, vertical: true)
                }
                HStack {
                    Button(action: toggleReflection) {
                        Label(playingReflection ? "Stop" : "Play",
                              systemImage: playingReflection ? "stop.fill" : "play.fill")
                    }
                    .disabled(reflectionAudio == nil)
                    if let seconds = reflection.durationSeconds {
                        Text(Duration.seconds(seconds.rounded()), format: .time(pattern: .minuteSecond))
                            .monospacedDigit().foregroundStyle(.secondary)
                    }
                    Spacer()
                    if reflection.fromRecorder != true {
                        Button("Regenerate", action: remakeReflection)
                            .disabled(makingReflection || !ReflectionGenerator.isAvailable)
                    }
                }
                LabeledContent("Perspective", value: ReflectionPerspective.named(reflection.perspective ?? "classic").name)
                if let voiceMenu {
                    LabeledContent("Voice") { voiceMenu }
                } else if let voice = reflection.voiceName {
                    LabeledContent("Voice", value: voice)
                }
                if reflection.fromRecorder == true {
                    LabeledContent("Made by", value: reflection.madeBy)
                    if let cost = reflection.estimatedCostUSD {
                        LabeledContent("Est. cost") {
                            Text(cost, format: .currency(code: "USD").precision(.fractionLength(4...6)))
                        }
                    }
                } else {
                    LabeledContent("Cost", value: "Free · on this \(ThisDevice.name)")
                }
                }.localOnlyRows(reflection.fromRecorder != true)
            } header: {
                LocalSectionHeader(title: "Reflection", isLocal: reflection.fromRecorder != true)
            } footer: {
                if reflection.fromRecorder == true {
                    Text("Written by the Recorder using OpenAI; spoken on this \(ThisDevice.name).")
                        .font(.caption).foregroundStyle(.secondary)
                } else {
                    LocalOnlyLabel(detail: "made with Apple’s on-device model and voice")
                }
            }
        } else if makingReflection {
            Section("Reflection") {
                LabeledContent("Reflection") { ProgressView().controlSize(.small) }
            }
        }
    }

    private func copy(_ text: String) {
        Platform.copy(text)
    }

    /// The original recording: play it and find it, or fetch it from the Recorder.
    @ViewBuilder private var audioRow: some View {
        LabeledContent("Audio") {
            if let audio {
                HStack(spacing: 6) {
                    Button(action: toggleAudio) {
                        Label(playingAudio ? "Stop" : "Play", systemImage: playingAudio ? "stop.fill" : "play.fill")
                    }
                    if Platform.canReveal {
                        Button { Platform.reveal(audio) } label: { Label("Show in Finder", systemImage: "folder") }
                            .labelStyle(.iconOnly)
                            .help("Show in Finder")
                    }
                }
            } else if let downloadProgress {
                ProgressView(value: downloadProgress).frame(width: 80)
            } else if note.onRecorder {
                Button(action: downloadAudio) { Label("Download", systemImage: "arrow.down.circle") }
                    .disabled(!canDownload)
            } else {
                Text("Not on this \(ThisDevice.name)").foregroundStyle(.secondary)
            }
        }
    }

    var body: some View {
        Form {
            reflectionSection
            Section {
                Group {
                LabeledContent("Model") {
                    if note.models.isEmpty {
                        Text(note.hasNoSpeech ? "No speech detected"
                                : note.transcript == nil ? "Not transcribed yet" : "Not recorded")
                            .foregroundStyle(.secondary)
                    } else {
                        VStack(alignment: .trailing, spacing: 2) {
                            ForEach(note.models, id: \.self) { Text($0).textSelection(.enabled) }
                        }
                    }
                }
                .help(note.models.count > 1
                      ? "The second model labelled the speakers."
                      : "The OpenAI model that transcribed the audio on the Recorder.")
                if !note.languageNames.isEmpty {
                    LabeledContent("Languages", value: note.languageNames.joined(separator: ", "))
                }
                if let words = note.transcript?.split(whereSeparator: \.isWhitespace).count, words > 0 {
                    LabeledContent("Words", value: words.formatted())
                }
                let seconds = durationSeconds
                if let seconds {
                    LabeledContent("Length") {
                        Text(Duration.seconds(seconds.rounded()), format: .time(pattern: .minuteSecond))
                    }
                }
                if note.transcribedHere == true {
                    LabeledContent("Est. cost", value: "Free, on this \(ThisDevice.name)")
                } else if !note.models.isEmpty {
                    LabeledContent("Est. cost") {
                        if let seconds, let cost = note.estimatedCost(durationSeconds: seconds) {
                            Text("≈ \(cost.formatted(.currency(code: "USD").precision(.fractionLength(cost < 0.01 ? 4 : 2))))")
                        } else {
                            Text(seconds == nil ? "Download audio to estimate" : "Unknown rate")
                                .foregroundStyle(.secondary)
                        }
                    }
                    .help("OpenAI list price per minute of audio, for each model that processed it.")
                }
                }.localOnlyRows(note.transcribedHere == true)
                audioRow
            } header: {
                LocalSectionHeader(title: "Transcription", isLocal: note.transcribedHere == true)
            } footer: {
                if note.transcribedHere == true {
                    LocalOnlyLabel(detail: "transcribed with Apple Speech")
                }
            }
            categorySection
            if let routeSection { routeSection }
            if let insights = note.insights {
                Section {
                    Group {
                    LabeledContent("Title", value: insights.title)
                    LabeledContent("Topic", value: insights.topic)
                    VStack(alignment: .leading, spacing: 6) {
                        Text("Key takeaways")
                        ForEach(Array(insights.takeaways.enumerated()), id: \.offset) { _, takeaway in
                            Text("• \(takeaway)")
                                .font(.callout).foregroundStyle(.secondary)
                                .textSelection(.enabled)
                                .fixedSize(horizontal: false, vertical: true)
                        }
                    }
                    if note.insights != nil {
                        VStack(alignment: .leading, spacing: 6) {
                            HStack {
                                Text("Visual")
                                Spacer()
                                Toggle("All styles", isOn: $showAllStyles)
                                    .toggleStyle(.switch)
                                    .controlSize(.mini)
                                    .help("Show every Topic style the Recorder offers.")
                            }
                            Picker("Text", selection: $topicText) {
                                ForEach(TopicText.allCases) { Text($0.label).tag($0.rawValue) }
                            }
                            .pickerStyle(.menu)
                            .help("Off: no words · Title: the core term · Few: the core term and a few topics.")
                            if showAllStyles {
                                LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 8) {
                                    ForEach(VisualVariant.favorites) { topicTile($0, side: 108) }
                                }
                            } else {
                                topicTile(selectedTopicStyle, side: 200)
                            }
                            #if os(macOS)
                            Button("Visual Lab…") { showingVisualLab = true }
                                .disabled(note.transcript?.isEmpty ?? true)
                                .help("Explore ten rubric-driven visuals and your own mix, generated on this Mac.")
                            #endif
                            Text("Preview only. The Recorder’s Topic style is set on the device in Settings › Sleep.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                                .fixedSize(horizontal: false, vertical: true)
                        }
                    }
                    VStack(alignment: .leading, spacing: 6) {
                        Text(insights.visualMark == nil ? "Mind map prompt" : "Visual idea")
                        Text(insights.mindMapPrompt)
                            .font(.callout).foregroundStyle(.secondary)
                            .textSelection(.enabled)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    LabeledContent("Made by", value: insights.madeBy)
                    if insights.fromRecorder == true {
                        if let cost = insights.estimatedCostUSD {
                            LabeledContent("Est. cost") {
                                Text(cost, format: .currency(code: "USD").precision(.fractionLength(4...6)))
                            }
                            .help("Estimated from OpenAI token usage and list rates.")
                        }
                    } else {
                        LabeledContent("Cost", value: "Free · on this \(ThisDevice.name)")
                    }
                    }.localOnlyRows(insights.fromRecorder != true)
                } header: {
                    LocalSectionHeader(title: "Insights", isLocal: insights.fromRecorder != true)
                } footer: {
                    if insights.fromRecorder == true {
                        Text("Generated by the Recorder using OpenAI.")
                            .font(.caption).foregroundStyle(.secondary)
                    } else {
                        LocalOnlyLabel(detail: "made with Apple’s on-device model")
                    }
                }
            } else if makingInsights {
                Section("Insights") {
                    LabeledContent("Insights") { ProgressView().controlSize(.small) }
                }
            }
            Section {
                Group {
                if let recorderName { LabeledContent("Recorder", value: recorderName) }
                LabeledContent("Recorder note", value: "#\(note.number)")
                if let created = note.created {
                    LabeledContent("Recorded") {
                        Text(created, format: .dateTime.month(.abbreviated).day().year().hour().minute())
                    }
                }
                LabeledContent("On the Recorder", value: note.onRecorder ? "Yes" : "Deleted")
                LabeledContent("Audio on this \(ThisDevice.name)") {
                    if let audio, let bytes = try? audio.resourceValues(forKeys: [.fileSizeKey]).fileSize {
                        Text(Int64(bytes), format: .byteCount(style: .file))
                    } else {
                        Text("Not downloaded").foregroundStyle(.secondary)
                    }
                }
                }.localOnlyRows(!note.onRecorder)
            } header: {
                LocalSectionHeader(title: "Recording", isLocal: !note.onRecorder)
            } footer: {
                if !note.onRecorder {
                    LocalOnlyLabel(detail: "the Recorder no longer has this note")
                }
            }
            if let transcript = note.transcript, !transcript.isEmpty {
                Section("Actions") {
                    Button("Copy Transcript") { copy(transcript) }
                    if let formatted = note.formattedTranscript {
                        Button("Copy Formatted Transcript") { copy(formatted) }
                    }
                    if let prompt = note.insights?.mindMapPrompt {
                        Button(note.insights?.visualMark == nil ? "Copy Mind Map Prompt" : "Copy Visual Idea") {
                            copy(prompt)
                        }
                    }
                    if let image = visualPreview(selectedTopicStyle) {
                        Button("Copy Selected Visual") {
                            Platform.copy(image)
                        }
                    }
                    if note.canMakeLocalInsights && NoteInsightsGenerator.isAvailable {
                        Button(note.insights == nil ? "Make Insights" : "Remake Insights", action: remakeInsights)
                            .disabled(makingInsights)
                    }
                }
            }
        }
        .formStyle(.grouped)
        #if os(macOS)
        .sheet(isPresented: $showingVisualLab) {
            VisualLabView(notes: allNotes.isEmpty ? [note] : allNotes, startingAt: note.id)
        }
        #endif
    }
}

/// Marks a note the Recorder transcribed and found nothing said in.
struct NoSpeechMark: View {
    var body: some View {
        Image(systemName: "waveform.slash")
            .font(.caption2)
            .foregroundStyle(.tertiary)
            .help("No speech detected")
            .accessibilityLabel("No speech")
    }
}

/// Shared by the note and Recorder pages, so the title stays put between them.
enum DetailLayout {
    /// Top inset: the large title's cap height lines up with the sidebar's
    /// first row text.
    static let titleTop: CGFloat = 20
}

/// A sidebar row's title: grays when the window goes inactive, like the
/// system's own sidebar labels, which an explicit .primary would not.
struct SidebarTitleStyle: ViewModifier {
    var dimmed = false
    #if os(macOS)
    @Environment(\.appearsActive) private var appearsActive
    #else
    private let appearsActive = true
    #endif

    func body(content: Content) -> some View {
        content.foregroundStyle(dimmed || !appearsActive ? .secondary : .primary)
    }
}

/// Colored sidebar marks lose their color when the window goes inactive.
struct InactiveGrayscale: ViewModifier {
    #if os(macOS)
    @Environment(\.appearsActive) private var appearsActive
    #else
    private let appearsActive = true
    #endif

    func body(content: Content) -> some View {
        content.grayscale(appearsActive ? 0 : 1)
    }
}

/// A note's primary action in the sidebar: just its icon, at the row's trailing edge.
/// A small button in a sidebar row. The system's bordered one keeps dark text on the
/// selected row's blue; this one turns white with blue text there.
struct SidebarRowButtonStyle: ButtonStyle {
    @Environment(\.backgroundProminence) private var prominence

    func makeBody(configuration: Configuration) -> some View {
        let selected = prominence == .increased
        configuration.label
            .font(.caption.weight(.medium))
            .foregroundStyle(selected ? AnyShapeStyle(Color.accentColor) : AnyShapeStyle(.primary))
            .padding(.horizontal, 8).padding(.vertical, 2)
            .background(selected ? AnyShapeStyle(.white) : AnyShapeStyle(.quaternary), in: Capsule())
            .opacity(configuration.isPressed ? 0.7 : 1)
            .contentShape(Capsule())
    }
}

struct ActionIconButton: View {
    let action: NoteAction
    let perform: () -> Void
    @State private var isHovered = false

    var body: some View {
        Button(action: perform) {
            Image(systemName: action.systemImage)
                .font(.body)
                .foregroundStyle(.secondary)
                .frame(width: 28, height: 28)
                // The button's shape appears only on hover, so rows stay quiet.
                .background {
                    RoundedRectangle(cornerRadius: 7)
                        .fill(.quaternary)
                        .opacity(isHovered ? 1 : 0)
                }
                .contentShape(RoundedRectangle(cornerRadius: 7))
        }
        .buttonStyle(.borderless)
        .onHover { isHovered = $0 }
        .animation(.easeOut(duration: 0.12), value: isHovered)
        .help(action.title)
        .accessibilityLabel(action.title)
    }
}
