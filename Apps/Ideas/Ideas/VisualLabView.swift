// The Visual Lab is a Mac design playground (wide, pointer-driven).
#if os(macOS)
import SwiftUI

/// Local playground for note visuals: ten rubric variants plus a mix of your own.
/// Nothing here syncs to the Recorder.
struct VisualLabView: View {
    /// Recordings to page through; only those with a transcript or insights.
    let notes: [LibraryNote]
    @State private var noteID: LibraryNote.ID
    /// Quick terms for every recording (saved or from insights), for the strip.
    @State private var acrossNotes: [LibraryNote.ID: VisualSemantics] = [:]
    @Environment(\.dismiss) private var dismiss
    @State private var semantics: VisualSemantics?
    @State private var generating = false
    @State private var failure: String?
    @State private var custom = VisualVariant.presets[0].rubric
    @State private var selected: VisualVariant.ID?
    @State private var round = 1
    @State private var showEarlier = false
    /// Likes and dislikes, keyed by rubric, kept across launches.
    @AppStorage("ideas.visualLab.feedback") private var feedbackData = Data()

    init(notes: [LibraryNote], startingAt id: LibraryNote.ID) {
        let usable = notes.filter { !($0.transcript ?? "").isEmpty || $0.insights != nil }
        self.notes = usable.isEmpty ? notes : usable
        _noteID = State(initialValue: self.notes.contains { $0.id == id } ? id : self.notes.first?.id ?? id)
    }

    private var index: Int { notes.firstIndex { $0.id == noteID } ?? 0 }
    private var note: LibraryNote { notes[index] }
    private var title: String { note.title }

    private static func source(of note: LibraryNote) -> String {
        note.insights?.source ?? NoteInsights.fingerprint(note.transcript ?? "")
    }
    private var source: String { Self.source(of: note) }

    private static func quickSemantics(_ note: LibraryNote) -> VisualSemantics? {
        VisualLabStore.load(source: source(of: note)) ?? note.insights.map(VisualSemantics.fromInsights)
    }

    private func page(_ step: Int) {
        guard !notes.isEmpty else { return }
        noteID = notes[(index + step + notes.count) % notes.count].id
    }

    var body: some View {
        HSplitView {
            ScrollView {
                VStack(alignment: .leading, spacing: 16) {
                    header
                    if let semantics {
                        termsSummary(semantics)
                        acrossRecordings
                        sectionTitle("Favorites × text options", "Your picks, each with every amount of text.")
                        ForEach(VisualVariant.favorites) { favorite in
                            VStack(alignment: .leading, spacing: 6) {
                                Text("\(favorite.name) · \(favorite.direction)").font(.headline)
                                ScrollView(.horizontal) {
                                    HStack(alignment: .top, spacing: 12) {
                                        ForEach(VisualRubric.TextAmount.allCases) { text in
                                            card(favorite.with(text), semantics: semantics, side: 160, compact: true)
                                        }
                                    }
                                }
                            }
                        }
                        sectionTitle("New directions", "Bolder experiments, often crossing two favorites.")
                        grid(VisualVariant.newDirections, semantics: semantics)
                        HStack(alignment: .firstTextBaseline) {
                            sectionTitle("Variations of your mix", "One or two attributes changed at a time.")
                            Spacer()
                            Button("More Variations") { round += 1 }
                            Button("Surprise Me") {
                                round += 1
                                custom = VisualVariant.surprise(round: round)
                                selected = nil
                            }
                        }
                        grid(VisualVariant.variations(of: custom, count: 6, round: round), semantics: semantics)
                        DisclosureGroup("Earlier round", isExpanded: $showEarlier) {
                            grid(VisualVariant.earlier, semantics: semantics)
                        }
                        .font(.headline)
                    } else if !generating {
                        ContentUnavailableView("No visual terms yet", systemImage: "circle.hexagongrid",
                                               description: Text("Generate them on this Mac to explore the variants."))
                    }
                }
                .padding(20)
            }
            .frame(minWidth: 520)
            mixEditor
                .frame(minWidth: 280, idealWidth: 300, maxWidth: 340)
        }
        .frame(minWidth: 1040, minHeight: 760)
        .toolbar {
            ToolbarItem(placement: .cancellationAction) { Button("Done") { dismiss() } }
        }
        .task {
            loadOrGenerate()
            for other in notes where acrossNotes[other.id] == nil {
                acrossNotes[other.id] = Self.quickSemantics(other)
            }
        }
        .onChange(of: noteID) {
            semantics = nil
            failure = nil
            generating = false
            loadOrGenerate()
        }
    }

    private var header: some View {
        HStack(alignment: .firstTextBaseline) {
            VStack(alignment: .leading, spacing: 2) {
                Text("Visual Lab").font(.title2.bold())
                Text("\(title) · local exploration only; the Recorder is unchanged.")
                    .foregroundStyle(.secondary)
            }
            Spacer()
            if notes.count > 1 {
                ControlGroup {
                    Button { page(-1) } label: { Label("Previous Recording", systemImage: "chevron.left") }
                        .keyboardShortcut("[", modifiers: .command)
                        .help("Previous recording (⌘[)")
                    Menu("\(index + 1) of \(notes.count)") {
                        Picker("Recording", selection: $noteID) {
                            ForEach(notes) { Text("#\($0.number) · \($0.title)").tag($0.id) }
                        }
                        .pickerStyle(.inline)
                    }
                    Button { page(1) } label: { Label("Next Recording", systemImage: "chevron.right") }
                        .keyboardShortcut("]", modifiers: .command)
                        .help("Next recording (⌘])")
                }
                .fixedSize()
            }
            if generating { ProgressView().controlSize(.small) }
            Button(semantics == nil ? "Generate" : "Regenerate") { generate() }
                .disabled(generating || !VisualSemanticsGenerator.isAvailable || (note.transcript ?? "").isEmpty)
                .help(VisualSemanticsGenerator.unavailableReason
                      ?? "Clusters the note's key points into single-word terms with Apple's on-device model.")
        }
    }

    /// Your mix on every recording, so a style can be judged across content.
    private var acrossRecordings: some View {
        VStack(alignment: .leading, spacing: 6) {
            sectionTitle("Your mix across recordings", "The same rubric on each note's own terms. Click one to open it.")
            ScrollViewReader { proxy in
                ScrollView(.horizontal) {
                    LazyHStack(alignment: .top, spacing: 12) {
                        ForEach(notes) { other in
                            let terms = other.id == noteID ? semantics : acrossNotes[other.id]
                            VStack(alignment: .leading, spacing: 4) {
                                Group {
                                    if let terms, let image = VisualLabRenderer.render(terms, title: other.title, rubric: custom) {
                                        Image(decorative: image, scale: 1).interpolation(.none).resizable()
                                    } else {
                                        Rectangle().fill(.quaternary)
                                    }
                                }
                                .frame(width: 140, height: 140)
                                .overlay(RoundedRectangle(cornerRadius: 2)
                                    .stroke(other.id == noteID ? Color.accentColor : .secondary.opacity(0.35),
                                            lineWidth: other.id == noteID ? 2 : 1))
                                Text("#\(other.number) · \(other.title)").font(.caption).lineLimit(1)
                                    .foregroundStyle(other.id == noteID ? .primary : .secondary)
                            }
                            .frame(width: 140)
                            .id(other.id)
                            .contentShape(Rectangle())
                            .onTapGesture { noteID = other.id }
                        }
                    }
                }
                .onChange(of: noteID) { proxy.scrollTo(noteID, anchor: .center) }
            }
        }
    }

    private func termsSummary(_ semantics: VisualSemantics) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 6) {
                Text("Core").foregroundStyle(.secondary)
                Text(semantics.core).bold()
                Spacer()
                Text(semantics.madeBy).font(.caption).foregroundStyle(.secondary)
            }
            ForEach(Array(semantics.topics.enumerated()), id: \.offset) { _, topic in
                HStack(alignment: .firstTextBaseline, spacing: 6) {
                    Text("\(topic.term) ·\(topic.weight)").bold()
                    Text(topic.points.map { "\($0.term) ·\($0.weight)" }.joined(separator: "  "))
                        .foregroundStyle(.secondary)
                }
                .font(.callout)
            }
            if let failure { Text(failure).font(.caption).foregroundStyle(.red) }
            if semantics.madeBy == "From insights", let reason = VisualSemanticsGenerator.unavailableReason {
                Text("Terms taken from the note’s insights. \(reason)")
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
        .padding(10)
        .background(.quaternary.opacity(0.5), in: RoundedRectangle(cornerRadius: 8))
        .textSelection(.enabled)
    }

    private func sectionTitle(_ title: String, _ detail: String) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(.title3.bold())
            Text(detail).font(.callout).foregroundStyle(.secondary)
        }
        .padding(.top, 8)
    }

    private func grid(_ variants: [VisualVariant], semantics: VisualSemantics) -> some View {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 220), spacing: 16)], alignment: .leading, spacing: 18) {
            ForEach(variants) { variant in card(variant, semantics: semantics) }
        }
    }

    private func card(_ variant: VisualVariant, semantics: VisualSemantics, side: CGFloat = 220,
                      compact: Bool = false) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            preview(VisualLabRenderer.render(semantics, title: title, rubric: variant.rubric),
                    name: variant.id, side: side)
                .overlay(RoundedRectangle(cornerRadius: 2)
                    .stroke(selected == variant.id ? Color.accentColor : .secondary.opacity(0.35),
                            lineWidth: selected == variant.id ? 2 : 1))
                .onTapGesture {
                    selected = variant.id
                    custom = variant.rubric
                }
            if compact {
                HStack {
                    Text(variant.direction).font(.caption).foregroundStyle(.secondary)
                    Spacer()
                    ratingButtons(variant.name, direction: variant.direction, rubric: variant.rubric)
                }
            } else {
                HStack(alignment: .firstTextBaseline) {
                    Text(variant.name).font(.headline)
                    Spacer()
                    Text(variant.direction).font(.caption).foregroundStyle(.secondary).lineLimit(1)
                    ratingButtons(variant.name, direction: variant.direction, rubric: variant.rubric)
                }
                Text(attributes(variant.rubric)).font(.caption).foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
                DisclosureGroup("Prompt") {
                    Text(variant.rubric.brief).font(.caption).textSelection(.enabled)
                        .fixedSize(horizontal: false, vertical: true)
                }
                .font(.caption)
            }
        }
        .frame(width: side)
        .help("Click to open it in Your mix · drag to export PNG")
    }

    private func preview(_ image: CGImage?, name: String, side: CGFloat = 220) -> some View {
        Group {
            if let image {
                Image(decorative: image, scale: 1)
                    .interpolation(.none)
                    .resizable()
                    .frame(width: side, height: side)
                    .onDrag { MindMapImage.dragProvider(for: image, noteNumber: note.number, name: "note-\(note.number)-\(name)") }
            } else {
                Rectangle().fill(.quaternary).frame(width: side, height: side)
            }
        }
    }

    private func attributes(_ rubric: VisualRubric) -> String { rubric.summary }

    // MARK: Feedback

    private var feedback: [String: VisualFeedback] {
        (try? JSONDecoder().decode([String: VisualFeedback].self, from: feedbackData)) ?? [:]
    }

    private func rate(_ name: String, direction: String, rubric: VisualRubric, _ verdict: VisualFeedback.Verdict) {
        var all = feedback
        if all[rubric.key]?.verdict == verdict {
            all[rubric.key] = nil
        } else {
            all[rubric.key] = VisualFeedback(name: name, direction: direction, rubric: rubric, verdict: verdict,
                                             noteNumber: note.number, noteTitle: title)
        }
        feedbackData = (try? JSONEncoder().encode(all)) ?? feedbackData
    }

    private func ratingButtons(_ name: String, direction: String, rubric: VisualRubric) -> some View {
        let verdict = feedback[rubric.key]?.verdict
        return HStack(spacing: 2) {
            Button { rate(name, direction: direction, rubric: rubric, .like) } label: {
                Image(systemName: verdict == .like ? "hand.thumbsup.fill" : "hand.thumbsup")
            }
            .foregroundStyle(verdict == .like ? Color.accentColor : .secondary)
            .help("I like this")
            Button { rate(name, direction: direction, rubric: rubric, .dislike) } label: {
                Image(systemName: verdict == .dislike ? "hand.thumbsdown.fill" : "hand.thumbsdown")
            }
            .foregroundStyle(verdict == .dislike ? Color.red : .secondary)
            .help("Don't like this")
        }
        .buttonStyle(.borderless)
        .font(.caption)
    }

    private var mixEditor: some View {
        Form {
            Section("Your mix") {
                if let semantics {
                    preview(VisualLabRenderer.render(semantics, title: title, rubric: custom), name: "mix")
                        .frame(maxWidth: .infinity)
                        .overlay(RoundedRectangle(cornerRadius: 2).stroke(.secondary.opacity(0.35)))
                    HStack {
                        Button("New Layout") { custom.seed += 1 }
                            .help("Same rubric and terms, another arrangement.")
                        Button("Surprise Me") {
                            round += 1
                            custom = VisualVariant.surprise(round: round)
                            selected = nil
                        }
                    }
                    Button("Copy Image") {
                        guard let image = VisualLabRenderer.render(semantics, title: title, rubric: custom) else { return }
                        Platform.copy(image)
                    }
                }
            }
            Section("Rubric") {
                // Picking an amount also sets its usual number of extra terms.
                Picker("Text", selection: Binding(get: { custom.text }, set: { text in
                    custom.text = text
                    custom.extraTerms = text.defaultExtraTerms
                })) {
                    ForEach(VisualRubric.TextAmount.allCases) { Text($0.title).tag($0) }
                }
                Stepper("Extra terms: \(custom.extraTerms)", value: $custom.extraTerms, in: 0...12)
                    .help("Words shown besides the title or core term: topics first, then key points.")
                Stepper("Clusters: \(custom.maxClusters)", value: $custom.maxClusters, in: 1...16)
                    .help("Key points drawn as clusters, heaviest first.")
                Picker("Max letters", selection: $custom.maxTermCharacters) {
                    ForEach([6, 8, 10, 12], id: \.self) { Text("\($0)").tag($0) }
                }
                Picker("Typeface", selection: $custom.typeface) {
                    ForEach(VisualRubric.Typeface.allCases) { Text($0.title).tag($0) }
                }
                LabeledContent("Type ramp", value: custom.typeface.ramp.map { "\(Int($0))" }.joined(separator: " · ") + " px")
                    .help("Sizes this face renders cleanly at 1 bit; every word snaps to one of them.")
                Picker("Term style", selection: $custom.termStyle) {
                    ForEach(VisualRubric.TermStyle.allCases) { Text($0.title).tag($0) }
                }
                Picker("Marks", selection: $custom.marks) {
                    ForEach(VisualRubric.Marks.allCases) { Text($0.title).tag($0) }
                }
                Picker("Arrangement", selection: $custom.arrangement) {
                    ForEach(VisualRubric.Arrangement.allCases) { Text($0.title).tag($0) }
                }
                Picker("Density", selection: $custom.density) {
                    ForEach(VisualRubric.Density.allCases) { Text($0.title).tag($0) }
                }
                Picker("Title", selection: $custom.title) {
                    ForEach(VisualRubric.TitleTreatment.allCases) { Text($0.title).tag($0) }
                }
            }
            Section("Feedback") {
                let ratings = Array(feedback.values)
                HStack {
                    Text("Your mix")
                    Spacer()
                    ratingButtons("Your mix", direction: "", rubric: custom)
                }
                LabeledContent("Rated", value: "\(ratings.filter { $0.verdict == .like }.count) liked · \(ratings.filter { $0.verdict == .dislike }.count) disliked")
                HStack {
                    Button("Copy Feedback") {
                        let sorted = ratings.sorted { ($0.verdict.rawValue, $0.name) > ($1.verdict.rawValue, $1.name) }
                        Platform.copy(VisualFeedback.payload(sorted))
                    }
                    .disabled(ratings.isEmpty)
                    .help("Copies likes, dislikes and their exact rubrics to paste into the chat.")
                    Button("Clear", role: .destructive) { feedbackData = Data() }
                        .disabled(ratings.isEmpty)
                }
            }
            Section("Prompt") {
                Text(custom.brief).font(.caption).textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)
                Button("Copy Prompt") {
                    Platform.copy(custom.brief)
                }
            }
        }
        .formStyle(.grouped)
    }

    private func loadOrGenerate() {
        if let saved = VisualLabStore.load(source: source) {
            semantics = saved
        } else if VisualSemanticsGenerator.isAvailable, !(note.transcript ?? "").isEmpty {
            generate()
        } else if let insights = note.insights {
            semantics = VisualSemantics.fromInsights(insights)
        }
    }

    private func generate() {
        guard let transcript = note.transcript, !transcript.isEmpty, !generating else { return }
        generating = true
        failure = nil
        let source = source
        let id = note.id, insights = note.insights
        Task {
            do {
                let made = try await VisualSemanticsGenerator.make(for: transcript, source: source)
                VisualLabStore.save(made)
                acrossNotes[id] = made
                guard noteID == id else { return }
                semantics = made
            } catch {
                guard noteID == id else { return }
                failure = "Could not generate: \(error.localizedDescription)"
                if semantics == nil, let insights { semantics = VisualSemantics.fromInsights(insights) }
            }
            generating = false
        }
    }
}
#endif
