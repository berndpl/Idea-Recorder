#if os(macOS)
import SwiftUI

/// A routed note's hint in the sidebar, in the style of a session
/// dock: the project's icon. A click continues its session or starts one in
/// Terminal; the tooltip says which.
struct RouteHintButton: View {
    let route: NoteRoute
    let perform: () -> Void
    @State private var isHovered = false

    private var help: String {
        guard let project = route.project else { return "" }
        return RouteSuggestion(project: project, session: route.session, tool: route.tool, isRouted: true).help
    }

    var body: some View {
        if let project = route.project {
            Button(action: perform) {
                ProjectIconView(project: project, size: 22)
                    .scaleEffect(isHovered ? 1.12 : 1)
                    .frame(width: 28, height: 28)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .onHover { hovering in
                withAnimation(.spring(response: 0.25, dampingFraction: 0.7)) { isHovered = hovering }
            }
            .help(help)
            .accessibilityLabel(help)
        }
    }
}

/// One of the note's suggested places, for the toolbar.
struct RouteSuggestion: Identifiable, Equatable {
    var project: NoteRoute.Project
    /// Nil: a new session in the project.
    var session: NoteRoute.Session?
    var tool: NoteRoute.Tool
    /// The note's own route, as in the sidebar; the others are alternatives.
    var isRouted: Bool

    var id: String { session.map { "\(project.path)#\($0.id)" } ?? project.path }

    var help: String {
        if let session {
            return "Continue “\(session.name)” in \(project.name) · \(tool.shortTitle)" + (session.running ? " · open" : "")
        }
        return "New \(tool.shortTitle) session in \(project.name)"
    }
}

/// The note toolbar's places to take it, like a dock of sessions: up to
/// three project icons, then a tile that picks any session or project. A
/// click attaches the note there and starts or continues the session in the
/// project's folder.
struct RouteSuggestionsBar: View {
    let suggestions: [RouteSuggestion]
    let sessions: () -> [RouteSuggestion]
    let projects: () -> [RouteSuggestion]
    /// Without a transcript there's nothing to match, only to pick by hand.
    var transcribed = true
    var launch: (_ suggestion: RouteSuggestion, _ startNew: Bool) -> Void
    /// The order first shown, so icons don't swap under the pointer when a
    /// click makes another project the route.
    @State private var order: [String] = []
    @State private var picking = false
    @State private var pickerHovered = false

    static let tile: CGFloat = 20

    private var ordered: [RouteSuggestion] {
        suggestions.enumerated().sorted { lhs, rhs in
            let l = order.firstIndex(of: lhs.element.project.path) ?? order.count + lhs.offset
            let r = order.firstIndex(of: rhs.element.project.path) ?? order.count + rhs.offset
            return l < r
        }.map(\.element)
    }

    var body: some View {
        // Tiles are 28 pt for 20 pt icons: 8 pt between icons and at the ends.
        HStack(spacing: 0) {
            ForEach(ordered, id: \.project.path) { suggestion in
                SuggestionTile(suggestion: suggestion, launch: launch)
            }
            Button {
                picking.toggle()
            } label: {
                Image(systemName: "plus")
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(.secondary)
                    .frame(width: Self.tile, height: Self.tile)
                    .overlay {
                        RoundedRectangle(cornerRadius: Self.tile * 8 / 30, style: .continuous)
                            .strokeBorder(.secondary.opacity(0.6), style: StrokeStyle(lineWidth: 1.2, dash: [2.5, 2]))
                    }
                    .scaleEffect(pickerHovered ? 1.12 : 1)
                    .frame(width: 28, height: 28)
                    .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .onHover { hovering in
                withAnimation(.spring(response: 0.25, dampingFraction: 0.7)) { pickerHovered = hovering }
            }
            .help(!transcribed ? "Not transcribed yet · pick a session or project"
                  : suggestions.isEmpty ? "No project matched · pick a session or project" : "Pick another session or project")
            .accessibilityLabel("Pick a session or project")
            .popover(isPresented: $picking, arrowEdge: .bottom) {
                RoutePicker(sessions: sessions(), projects: projects()) { suggestion in
                    picking = false
                    launch(suggestion, false)
                }
            }
        }
        .padding(.horizontal, 4)
        .accessibilityElement(children: .contain)
        .accessibilityLabel("Send to a project")
        .onAppear { order = suggestions.map(\.project.path) }
        .onChange(of: suggestions.map(\.project.path)) { _, paths in
            order += paths.filter { !order.contains($0) }
        }
        .animation(.smooth, value: ordered.map(\.id))
    }
}

private struct SuggestionTile: View {
    let suggestion: RouteSuggestion
    var launch: (_ suggestion: RouteSuggestion, _ startNew: Bool) -> Void
    @State private var isHovered = false

    private let size = RouteSuggestionsBar.tile

    var body: some View {
        Button {
            launch(suggestion, false)
        } label: {
            ProjectIconView(project: suggestion.project, size: size)
                .overlay {
                    // The note's route, as the sidebar shows it.
                    if suggestion.isRouted {
                        RoundedRectangle(cornerRadius: size * 8 / 30 + 2, style: .continuous)
                            .strokeBorder(Color.accentColor, lineWidth: 1.5)
                            .padding(-2)
                    }
                }
                .scaleEffect(isHovered ? 1.12 : 1)
                .frame(width: 28, height: 28)
                .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .onHover { hovering in
            withAnimation(.spring(response: 0.25, dampingFraction: 0.7)) { isHovered = hovering }
        }
        .help(suggestion.help)
        .accessibilityLabel(suggestion.help)
        .contextMenu {
            if let session = suggestion.session {
                Button("Continue “\(session.menuTitle)”", systemImage: "arrow.turn.down.right") {
                    launch(suggestion, false)
                }
            }
            Button("New \(suggestion.tool.shortTitle) Session", systemImage: "plus") { launch(suggestion, true) }
            Divider()
            Button("Reveal \(suggestion.project.name) in Finder", systemImage: "folder") {
                NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: suggestion.project.path)])
            }
        }
    }
}

/// Picks any recent session or project for the note, with search.
struct RoutePicker: View {
    let sessions: [RouteSuggestion]
    let projects: [RouteSuggestion]
    var pick: (RouteSuggestion) -> Void
    @State private var query = ""
    /// The row Return picks, moved with the arrow keys.
    @State private var selected: String?
    /// When the arrow keys last moved it: the list then scrolls under a still
    /// pointer, which mustn't take the selection back.
    @State private var movedByKey = Date.distantPast

    private func matches(_ suggestion: RouteSuggestion) -> Bool {
        let query = query.trimmingCharacters(in: .whitespaces)
        guard !query.isEmpty else { return true }
        return suggestion.project.name.localizedCaseInsensitiveContains(query)
            || (suggestion.session?.name.localizedCaseInsensitiveContains(query) ?? false)
    }

    var body: some View {
        let sessions = sessions.filter(matches)
        let projects = projects.filter(matches)
        let rows = sessions + projects
        let current = rows.first { $0.id == selected } ?? rows.first
        VStack(spacing: 0) {
            TextField("Search Sessions and Projects", text: $query)
                .textFieldStyle(.roundedBorder)
                .onSubmit { if let current { pick(current) } }
                .onKeyPress(.downArrow) { move(1, in: rows, from: current) }
                .onKeyPress(.upArrow) { move(-1, in: rows, from: current) }
                .onChange(of: query) { selected = nil }
                .padding(10)
            Divider()
            if sessions.isEmpty && projects.isEmpty {
                Text(self.projects.isEmpty ? "No projects read yet. Add project folders in Session Suggestion, under Processing on the Recorder's page."
                                           : "No matches")
                    .font(.callout).foregroundStyle(.secondary)
                    .multilineTextAlignment(.center)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                    .padding(.horizontal, 16)
            } else {
                ScrollViewReader { proxy in
                List {
                    if !sessions.isEmpty {
                        Section("Recent Sessions") {
                            ForEach(sessions) { row($0, selected: $0.id == current?.id) }
                        }
                    }
                    if !projects.isEmpty {
                        Section("New Session In") {
                            ForEach(projects) { row($0, selected: $0.id == current?.id) }
                        }
                    }
                }
                .listStyle(.sidebar)
                .scrollContentBackground(.hidden)
                .onChange(of: selected) { _, id in
                    if let id { proxy.scrollTo(id) }
                }
                }
            }
        }
        .frame(width: 320, height: 380, alignment: .top)
    }

    private func row(_ suggestion: RouteSuggestion, selected: Bool) -> some View {
        PickerRow(suggestion: suggestion, selected: selected, hover: {
            if Date.now.timeIntervalSince(movedByKey) > 0.4 { self.selected = suggestion.id }
        }) { pick(suggestion) }
            .id(suggestion.id)
    }

    private func move(_ step: Int, in rows: [RouteSuggestion], from current: RouteSuggestion?) -> KeyPress.Result {
        guard !rows.isEmpty else { return .ignored }
        let index = current.flatMap { current in rows.firstIndex { $0.id == current.id } } ?? 0
        selected = rows[min(max(index + step, 0), rows.count - 1)].id
        movedByKey = .now
        return .handled
    }
}

private struct PickerRow: View {
    let suggestion: RouteSuggestion
    var selected = false
    /// Hovering selects, as in menus, so only one row is ever marked.
    var hover: () -> Void
    var pick: () -> Void

    var body: some View {
        Button(action: pick) {
            HStack(spacing: 10) {
                ProjectIconView(project: suggestion.project, size: 22)
                VStack(alignment: .leading, spacing: 1) {
                    Text(suggestion.session?.name ?? suggestion.project.name)
                        .lineLimit(1).truncationMode(.tail)
                    if let session = suggestion.session {
                        HStack(spacing: 4) {
                            if session.running {
                                Circle().fill(.green).frame(width: 6, height: 6)
                                    .accessibilityLabel("Open")
                            }
                            Text(suggestion.project.name).lineLimit(1).truncationMode(.tail)
                            Text("· \(session.updated.formatted(.relative(presentation: .named)))").fixedSize()
                        }
                        .font(.caption).foregroundStyle(.secondary)
                    }
                }
                Spacer(minLength: 0)
            }
            .padding(.vertical, 3).padding(.horizontal, 6)
            .background(selected ? AnyShapeStyle(.quaternary) : AnyShapeStyle(.clear),
                        in: RoundedRectangle(cornerRadius: 6, style: .continuous))
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .onHover { if $0 { hover() } }
        .accessibilityAddTraits(selected ? .isSelected : [])
        .listRowInsets(EdgeInsets(top: 0, leading: 4, bottom: 0, trailing: 4))
        .help(suggestion.help)
    }
}

/// The note detail's Route section: where the note goes, why, and the
/// buttons that start or continue the session there.
struct RouteSection: View {
    let route: NoteRoute
    let shown: Bool
    let projects: [RoutingProject]
    var launch: (_ startNew: Bool) -> Void
    var correct: (NoteRoute.Project?) -> Void
    var reroute: () -> Void

    var body: some View {
        Section {
            LabeledContent("Project") {
                // A menu's label drops sizing, so the icon sits beside it.
                HStack(spacing: 6) {
                    if shown, let project = route.project { ProjectIconView(project: project, size: 16) }
                    projectMenu
                }
            }
            if shown, let project = route.project {
                if let session = route.session {
                    LabeledContent("Session") {
                        Text(session.name).lineLimit(1).truncationMode(.tail)
                            .help(session.running ? "\(session.name) · open" : session.name)
                    }
                }
                Text(why)
                    .font(.callout).foregroundStyle(.secondary)
                    .lineLimit(2)
                    .fixedSize(horizontal: false, vertical: true)
                // Side by side, or stacked when the labels don't fit (German, narrow).
                ViewThatFits(in: .horizontal) {
                    HStack(spacing: 8) { launchButtons(project: project) }
                    VStack(alignment: .leading, spacing: 8) { launchButtons(project: project) }
                }
            }
        } header: {
            LocalSectionHeader(title: "Session Suggestion", isLocal: true)
        } footer: {
            LocalOnlyLabel(detail: route.corrected == true ? "picked by you" : "matched to your projects and sessions")
        }
    }

    @ViewBuilder private func launchButtons(project: NoteRoute.Project) -> some View {
        if let session = route.session {
            Button("Continue", systemImage: "arrow.turn.down.right") { launch(false) }
                .buttonStyle(.borderedProminent)
                .fixedSize()
                .help("Sends the note to “\(session.name)”, or resumes it with the note")
            Button("New Session", systemImage: "plus") { launch(true) }
                .fixedSize()
                .help("Starts \(route.tool.title) in \(project.name) in Terminal instead")
        } else {
            Button("New \(route.tool.shortTitle) Session", systemImage: "plus") { launch(true) }
                .buttonStyle(.borderedProminent)
                .fixedSize()
                .help("Starts \(route.tool.title) in \(project.name) in Terminal, with the note")
        }
    }

    /// The strongest reason and how sure: "Mentions “recorder” · 65 % sure".
    private var why: String {
        let reason = route.reasons.first { !$0.hasPrefix("like ") && !$0.hasPrefix("picked by the") }
        var parts = reason.map { [$0] } ?? []
        if route.corrected != true { parts.append("\(RoutingSettingsView.percent(route.confidence)) sure") }
        return parts.joined(separator: " · ").capitalizedFirst
    }

    /// The project, and picking another, like the Voice row of Reflection.
    private var projectMenu: some View {
        Menu {
            let alternatives = route.alternatives.filter { $0 != route.project }
            ForEach(alternatives, id: \.path) { project in
                Button(project.name) { correct(project) }
            }
            if !alternatives.isEmpty { Divider() }
            Menu("All Projects") {
                ForEach(projects, id: \.path) { project in
                    Button(project.name) { correct(.init(path: project.path, name: project.name)) }
                }
            }
            Divider()
            Button("Not a Project Note") { correct(nil) }
                .disabled(route.project == nil && route.corrected == true)
            if route.corrected == true {
                Button("Let Ideas Decide", action: reroute)
            }
        } label: {
            Text(shown ? route.project?.name ?? "None" : "None")
        }
        .menuStyle(.button)
        .buttonStyle(.borderless)
        .fixedSize()
        .help("Pick another project")
    }
}

/// The flow's card for matching notes to projects; its settings are below the flow, in the same color.
struct RoutingCard: View {
    let model: NotesModel
    /// Notes of the shown Recorder that matched a project.
    let matched: Int
    @AppStorage(RoutingSettings.toolKey) private var tool = NoteRoute.Tool.copilot.rawValue

    /// "Copilot · 60 projects", or what is missing.
    private var detail: String {
        guard !RoutingSources.paths.isEmpty else { return "Choose your project folders" }
        guard let index = model.routingIndex else {
            return model.refreshingRoutingIndex ? "Reading projects…" : "Projects not read yet"
        }
        let agent = NoteRoute.Tool(rawValue: tool)?.shortTitle ?? index.tool.shortTitle
        return "\(agent) · \(index.projects.count == 1 ? "1 project" : "\(index.projects.count) projects")"
    }

    var body: some View {
        FlowCard(title: "Session Suggestion", symbol: "arrow.triangle.branch", detail: detail,
                 count: !RoutingSources.paths.isEmpty ? (matched == 1 ? "1 note" : "\(matched) notes") : nil,
                 tint: FlowTint.routing)
    }
}

/// The card's settings: where projects come from, which agent's sessions
/// count, and how sure a match must be to show.
struct RoutingSettingsView: View {
    let model: NotesModel
    @Binding var isOpen: Bool
    @AppStorage(RoutingSettings.toolKey) private var tool = NoteRoute.Tool.copilot.rawValue
    @AppStorage(RoutingSettings.thresholdKey) private var threshold = RoutingSettings.defaultThreshold
    @State private var sources = RoutingSources.paths

    /// "65 %" in the reader's locale, as the battery is shown.
    static func percent(_ value: Double) -> String {
        value.formatted(.percent.precision(.fractionLength(0)))
    }

    var body: some View {
        FunctionSettings(title: "Session Suggestion", symbol: "arrow.triangle.branch", tint: FlowTint.routing,
                         detail: (NoteRoute.Tool(rawValue: tool) ?? .copilot).shortTitle,
                         problem: sources.isEmpty ? "No project folder" : nil, isOpen: $isOpen) {
            HStack(spacing: 8) {
                Text("Project Folders")
                    .help("Matches each note to a project and a recent session, on this \(ThisDevice.name) and free.")
                Spacer(minLength: 12)
                folders
            }
            HStack(spacing: 8) {
                Text("Agent")
                Spacer()
                Picker("Agent", selection: $tool) {
                    ForEach(NoteRoute.Tool.allCases) { tool in
                        Text(tool.shortTitle).tag(tool.rawValue)
                    }
                }
                .labelsHidden()
                .pickerStyle(.segmented)
                .fixedSize()
                .onChange(of: tool) { _, _ in refresh() }
            }
            HStack(spacing: 8) {
                Text("Show matches from")
                Spacer()
                Slider(value: $threshold, in: 0.3...0.9)
                    .frame(width: 160)
                Text("\(Self.percent(threshold)) sure").monospacedDigit()
                    .foregroundStyle(.secondary)
                    .frame(minWidth: 64, alignment: .trailing)
            }
            .help("Lower shows more matches, and more wrong ones.")
            // Last, like Storage's footer: what the index holds.
            HStack(spacing: 8) {
                Label(indexSummary, systemImage: "square.stack.3d.up")
                    .lineLimit(1).truncationMode(.middle)
                Spacer()
                if model.refreshingRoutingIndex {
                    ProgressView().controlSize(.small)
                }
                Button("Refresh", action: refresh)
                    .buttonStyle(.borderless)
                    .disabled(model.refreshingRoutingIndex || sources.isEmpty)
            }
            .font(.callout).foregroundStyle(.secondary)
        }
    }

    /// Where projects are looked for. Without a folder nothing is read or matched, so routing needs no switch.
    @ViewBuilder
    private var folders: some View {
        if sources.isEmpty {
            Button("Add Folder…", action: addFolder)
                .help("Add the folder that holds your coding projects to match notes to them.")
        } else {
            Menu {
                ForEach(sources, id: \.self) { path in
                    Button("Remove \(abbreviated(path))", systemImage: "minus.circle") { remove(path) }
                }
                Divider()
                Button("Add Folder…", systemImage: "plus", action: addFolder)
            } label: {
                Label(sources.count == 1 ? abbreviated(sources[0]) : "\(sources.count) folders", systemImage: "folder")
                    .labelStyle(.titleAndIcon)
                    .lineLimit(1).truncationMode(.middle)
            }
            .menuStyle(.button)
            .buttonStyle(.borderless)
            .fixedSize()
            .help("Projects are looked for in:\n" + sources.map(abbreviated).joined(separator: "\n"))
        }
    }

    private var indexSummary: String {
        guard let index = model.routingIndex else {
            return model.refreshingRoutingIndex ? "Reading projects…" : "Not read yet"
        }
        let projects = index.projects.count == 1 ? "1 project" : "\(index.projects.count) projects"
        let sessions = index.sessions.count == 1 ? "1 \(index.tool.shortTitle) session"
            : "\(index.sessions.count) \(index.tool.shortTitle) sessions"
        return "\(projects) · \(sessions) · \(index.built.formatted(.relative(presentation: .named)))"
    }

    private func abbreviated(_ path: String) -> String {
        path.hasPrefix(RoutingSources.home) ? "~" + path.dropFirst(RoutingSources.home.count) : path
    }

    private func refresh() {
        Task { await model.refreshRoutingIndex() }
    }

    private func remove(_ path: String) {
        RoutingSources.remove(path)
        sources = RoutingSources.paths
        refresh()
    }

    private func addFolder() {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.allowsMultipleSelection = false
        panel.prompt = "Add"
        panel.message = "Choose a folder with projects to route notes to."
        guard panel.runModal() == .OK, let url = panel.url else { return }
        RoutingSources.add(url)
        ProjectIcon.forget()
        sources = RoutingSources.paths
        refresh()
    }
}

private extension String {
    var capitalizedFirst: String { prefix(1).uppercased() + dropFirst() }
}
#endif
