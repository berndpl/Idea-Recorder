import SwiftUI

/// What the Recorder and this Mac have made from the notes so far, stage by
/// stage, with estimated OpenAI costs (list prices, no account discounts).
struct ProcessingPipeline: Equatable {
    struct Stage: Equatable {
        var count = 0
        var models: [String] = []
        var cost = 0.0
        /// Processed notes whose cost isn't known (no audio length or rate, older firmware).
        var unpriced = 0

        mutating func add(models names: [String], cost: Double?) {
            count += 1
            for name in names where !name.isEmpty && !models.contains(name) { models.append(name) }
            if let cost { self.cost += cost } else { unpriced += 1 }
        }
    }

    var recordings = 0
    /// Total length of the recordings whose audio is on this Mac.
    var recordedSeconds = 0.0
    var recordingsWithLength = 0
    var transcription = Stage()
    var insights = Stage()
    /// Insights made free on this Mac by the Apple on-device model.
    var localInsights = 0
    var markdown = Stage()
    var recorderReflections = Stage()
    var localReflections = 0
    var spokenReflections = 0
    var reflections: Int { recorderReflections.count + localReflections }
    /// Sorted into a category (by the Recorder or on this device), and of
    /// those, matched to a project on the Mac.
    var sorted = 0
    /// Of those, sorted by the on-device model here instead of the Recorder's request.
    var sortedHere = 0
    var routed = 0

    var total: Double { transcription.cost + insights.cost + markdown.cost + recorderReflections.cost }
    var unpriced: Int { transcription.unpriced + insights.unpriced + markdown.unpriced + recorderReflections.unpriced }

    init() {}

    init(notes: [LibraryNote], durations: [UUID: Double], spokenReflectionIDs: Set<UUID>,
         routingThreshold: Double = RoutingSettings.threshold) {
        recordings = notes.count
        for note in notes {
            if note.classification != nil, note.transcript != nil {
                sorted += 1
                if note.classification?.fromRecorder != true { sortedHere += 1 }
            }
            if note.shownRoute(threshold: routingThreshold) != nil { routed += 1 }
            let seconds = durations[note.id]
            if let seconds {
                recordedSeconds += seconds
                recordingsWithLength += 1
            }
            if note.transcript != nil, !note.models.isEmpty {
                transcription.add(models: note.models,
                                  cost: seconds.flatMap { note.estimatedCost(durationSeconds: $0) })
            }
            if let insights = note.insights {
                if insights.fromRecorder == true {
                    self.insights.add(models: [insights.madeBy], cost: insights.estimatedCostUSD)
                } else {
                    localInsights += 1
                }
            }
            if let draft = note.recorderReflection {
                recorderReflections.add(models: draft.madeBy.map { [$0] } ?? [], cost: draft.estimatedCostUSD)
            } else if let reflection = note.reflection {
                if reflection.fromRecorder == true {
                    recorderReflections.add(models: [reflection.madeBy], cost: reflection.estimatedCostUSD)
                } else {
                    localReflections += 1
                }
            }
            if spokenReflectionIDs.contains(note.id) { spokenReflections += 1 }
            if note.formattedTranscript != nil {
                markdown.add(models: note.markdownModel.map { [$0] } ?? [], cost: note.markdownCostUSD)
            }
        }
    }
}

/// The Recorder's processing as a flow chart: Recording → Transcription → one card per
/// request. The Recorder asks once for title, visual, category and reflection
/// (`online::insightsBody`), so they share a card; the reflection goes on to Spoken Reflection.
/// On the Mac Session Suggestion, and Formatted Markdown, a request of its own. The cards carry the names of
/// what people get from them, not of the technical step.
struct ProcessingPipelineView: View {
    let pipeline: ProcessingPipeline
    /// Off where the caller shows the total itself (beside the API key).
    var showsTotal = true
    /// The Mac's card for sessions, given how many notes matched a project.
    var routing: ((_ matched: Int) -> AnyView)? = nil
    /// The gap between the two stages after the fork.
    static let stackSpacing: CGFloat = 10

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .center, spacing: 0) {
                node("Recording", symbol: "waveform", detail: recordingDetail,
                     count: notes(pipeline.recordings), cost: nil, used: pipeline.recordings > 0)
                    .fixedSize(horizontal: false, vertical: true)
                arrow
                node("Transcription", symbol: "text.quote", detail: models(pipeline.transcription),
                     count: notes(pipeline.transcription.count), cost: pipeline.transcription,
                     used: pipeline.transcription.count > 0, tint: FlowTint.openAI)
                    .fixedSize(horizontal: false, vertical: true)
                    .anchorPreference(key: ForkAnchors.self, value: .bounds) { ["source": $0] }
                Color.clear.frame(width: 40)
                VStack(spacing: Self.stackSpacing) {
                    FlowGroupCard(outputs: [
                        .init(title: "Title & Visual", symbol: "sparkles",
                              count: notes(pipeline.insights.count + pipeline.localInsights),
                              detail: madeHere(pipeline.localInsights)),
                        .init(title: "Action Suggestion", symbol: "tag", count: notes(pipeline.sorted),
                              detail: madeHere(pipeline.sortedHere)),
                        .init(title: "Reflection", symbol: "person.wave.2", count: notes(pipeline.reflections),
                              detail: madeHere(pipeline.localReflections)),
                    ], detail: requestModels, cost: requestCost, tint: FlowTint.openAI)
                        .anchorPreference(key: ForkAnchors.self, value: .bounds) { ["request": $0] }
                    downArrow
                    node("Spoken Reflection", symbol: "speaker.wave.2", detail: "On-device speech",
                         count: notes(pipeline.spokenReflections), cost: nil, used: pipeline.spokenReflections > 0)
                    // Its own branch: it is matched from the transcript, the category only weighs in.
                    if let routing {
                        routing(pipeline.routed)
                            .anchorPreference(key: ForkAnchors.self, value: .bounds) { ["session": $0] }
                    }
                    node("Formatted Markdown", symbol: "text.alignleft", detail: models(pipeline.markdown),
                         count: notes(pipeline.markdown.count), cost: pipeline.markdown,
                         used: pipeline.markdown.count > 0, tint: FlowTint.openAI)
                        .anchorPreference(key: ForkAnchors.self, value: .bounds) { ["markdown": $0] }
                }
            }
            .fixedSize(horizontal: false, vertical: true)
            // The fork meets each stacked card at its own center, whatever
            // their heights.
            .overlayPreferenceValue(ForkAnchors.self) { anchors in
                GeometryReader { proxy in
                    if let source = anchors["source"] {
                        ForkPath(source: proxy[source],
                                 targets: ["request", "session", "markdown"].compactMap { anchors[$0].map { proxy[$0] } })
                            .stroke(.secondary, style: StrokeStyle(lineWidth: 1.5, lineCap: .round, lineJoin: .round))
                    }
                }
            }
            if showsTotal, pipeline.transcription.count + pipeline.insights.count + pipeline.markdown.count +
                pipeline.recorderReflections.count > 0 {
                // A footer like Storage's notes and screenshots row.
                Divider()
                HStack {
                    Label("Total so far", systemImage: "dollarsign.circle")
                    Spacer()
                    Text(dollars(pipeline.total)).monospacedDigit()
                }
                .font(.callout).foregroundStyle(.secondary)
            }
        }
    }

    private var recordingDetail: String {
        guard pipeline.recordingsWithLength > 0 else { return "On the Recorder" }
        let minutes = Int((pipeline.recordedSeconds / 60).rounded())
        return "\(minutes) min of audio on this \(ThisDevice.name)"
    }

    /// Older firmware wrote reflections in a request of their own; their models and cost count here too.
    private var requestModels: String {
        let names = pipeline.insights.models + pipeline.recorderReflections.models.filter { !pipeline.insights.models.contains($0) }
        if !names.isEmpty { return names.joined(separator: ", ") }
        return pipeline.localInsights + pipeline.sortedHere + pipeline.localReflections > 0 ? "Apple on-device" : "Not used yet"
    }

    private var requestCost: String? {
        guard pipeline.insights.count + pipeline.recorderReflections.count > 0 else { return nil }
        return dollars(pipeline.insights.cost + pipeline.recorderReflections.cost)
    }

    /// Set only where the on-device model did some of them, instead of the request.
    private func madeHere(_ count: Int) -> String? {
        count > 0 ? "\(count) on this \(ThisDevice.name) (free)" : nil
    }

    private func notes(_ count: Int) -> String { count == 1 ? "1 note" : "\(count) notes" }

    private func models(_ stage: ProcessingPipeline.Stage) -> String {
        stage.models.isEmpty ? "Not used yet" : stage.models.joined(separator: ", ")
    }

    private func dollars(_ value: Double) -> String { Self.dollars(value) }

    static func dollars(_ value: Double) -> String {
        value.formatted(.currency(code: "USD").precision(.fractionLength(value > 0 && value < 0.1 ? 4 : 2)))
    }

    private func node(_ title: String, symbol: String, detail: String, count: String,
                      cost: ProcessingPipeline.Stage?, used: Bool, tint: Color? = nil) -> some View {
        FlowCard(title: title, symbol: symbol, detail: used ? detail : "Not used yet",
                 count: used ? count : nil, cost: cost.map { $0.count > 0 && $0.unpriced == $0.count ? "Cost unknown" : dollars($0.cost) }, tint: tint)
    }

    /// From one card to the one below it that takes its result further.
    private var downArrow: some View {
        Image(systemName: "arrow.down")
            .font(.caption.weight(.semibold))
            .foregroundStyle(.secondary)
            .accessibilityHidden(true)
    }

    private var arrow: some View {
        FlowArrow(branches: 1)
            .stroke(.secondary, style: StrokeStyle(lineWidth: 1.5, lineCap: .round, lineJoin: .round))
            .frame(width: 30)
    }

}

/// A dot of one color joins a stage's card with the settings it runs on, below the flow.
/// A card without settings of its own has none.
enum FlowTint {
    static let openAI = Color.indigo
    /// Matching stays on the Mac: the color of everything made only here.
    static let routing = ThisDevice.tint
    /// The flow cards share one quiet backplate.
    static let backplate = AnyShapeStyle(.quaternary.opacity(0.6))
}

/// A title, followed by the dot that joins card and settings.
struct FlowTitle: View {
    let title: String
    let symbol: String
    let tint: Color?

    var body: some View {
        HStack(spacing: 6) {
            Label(title, systemImage: symbol)
            if let tint { Circle().fill(tint).frame(width: 6, height: 6).accessibilityHidden(true) }
        }
    }
}

/// One function of the processing below the flow: closed, what it runs on;
/// a click anywhere on the row opens everything that can be changed about it.
struct FunctionSettings<Content: View>: View {
    let title: String
    let symbol: String
    let tint: Color
    /// The model or agent it uses.
    let detail: String
    /// What keeps it from working, shown instead of `detail`: it must not hide in a closed row.
    var problem: String? = nil
    @Binding var isOpen: Bool
    @ViewBuilder let content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            Button { withAnimation(.snappy(duration: 0.2)) { isOpen.toggle() } } label: {
                HStack(spacing: 8) {
                    FlowTitle(title: title, symbol: symbol, tint: tint)
                    Spacer(minLength: 12)
                    if let problem {
                        Label(problem, systemImage: "exclamationmark.triangle.fill")
                            .labelStyle(.titleAndIcon).foregroundStyle(.orange)
                    } else {
                        Text(detail).foregroundStyle(.secondary)
                    }
                    Text(isOpen ? "Done" : "Edit").foregroundStyle(.tint)
                        .frame(minWidth: 36, alignment: .trailing)
                }
                .lineLimit(1)
                .padding(10)
                .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .accessibilityHint(isOpen ? "Closes the settings" : "Opens the settings")
            if isOpen {
                VStack(alignment: .leading, spacing: 10) { content }.padding([.horizontal, .bottom], 10)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .clipped()
    }
}

/// A stage's card in the flow. Without a count its last line is left out.
struct FlowCard: View {
    let title: String
    let symbol: String
    let detail: String
    let count: String?
    /// Nil: free.
    var cost: String? = nil
    var tint: Color? = nil

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            FlowTitle(title: title, symbol: symbol, tint: tint).font(.subheadline.weight(.semibold))
                .fixedSize(horizontal: false, vertical: true)
            Text(detail).font(.caption).foregroundStyle(.secondary).lineLimit(2)
                .fixedSize(horizontal: false, vertical: true)
            if let count {
                Spacer(minLength: 6)
                HStack(alignment: .firstTextBaseline) {
                    Text(count).font(.caption).foregroundStyle(.secondary)
                    Spacer(minLength: 4)
                    if let cost {
                        Text(cost).font(.caption.weight(.semibold)).monospacedDigit()
                    } else {
                        Text("Free").font(.caption).foregroundStyle(.secondary)
                    }
                }
            }
        }
        .padding(10)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(RoundedRectangle(cornerRadius: 8).fill(FlowTint.backplate))
    }
}

/// One request with several results: they stand apart by dividers, and share the model and the cost below.
struct FlowGroupCard: View {
    struct Output: Identifiable {
        let title: String
        let symbol: String
        let count: String
        var detail: String? = nil
        var id: String { title }
    }
    let outputs: [Output]
    let detail: String
    let cost: String?
    let tint: Color

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            ForEach(outputs) { output in
                VStack(alignment: .leading, spacing: 4) {
                    FlowTitle(title: output.title, symbol: output.symbol, tint: tint).font(.subheadline.weight(.semibold))
                        .fixedSize(horizontal: false, vertical: true)
                    Text([output.count, output.detail].compactMap { $0 }.joined(separator: " · "))
                        .font(.caption).foregroundStyle(.secondary)
                }
                Divider()
            }
            HStack(alignment: .firstTextBaseline) {
                Text(detail).font(.caption).foregroundStyle(.secondary).lineLimit(2)
                Spacer(minLength: 4)
                if let cost { Text(cost).font(.caption.weight(.semibold)).monospacedDigit() }
            }
        }
        .padding(10)
        .frame(maxWidth: .infinity, alignment: .topLeading)
        .background(RoundedRectangle(cornerRadius: 8).fill(FlowTint.backplate))
        .help("One request to OpenAI returns all of these.")
    }
}

/// A straight arrow across its frame's middle, `gap` from either card.
struct FlowArrow: Shape {
    var branches = 1
    static let gap: CGFloat = 6

    func path(in rect: CGRect) -> Path {
        ForkPath.arrow(from: CGPoint(x: rect.minX + Self.gap, y: rect.midY),
                       to: CGPoint(x: rect.maxX - Self.gap, y: rect.midY))
    }
}

/// The cards the fork joins, by role: "source", then "request", "session" and "markdown".
struct ForkAnchors: PreferenceKey {
    static let defaultValue: [String: Anchor<CGRect>] = [:]
    static func reduce(value: inout [String: Anchor<CGRect>], nextValue: () -> [String: Anchor<CGRect>]) {
        value.merge(nextValue()) { $1 }
    }
}

/// Connects the source card's right-edge center to each target's left-edge
/// center, `FlowArrow.gap` from the cards, as the straight arrow.
struct ForkPath: Shape {
    let source: CGRect
    let targets: [CGRect]

    func path(in _: CGRect) -> Path {
        var path = Path()
        let start = CGPoint(x: source.maxX + FlowArrow.gap, y: source.midY)
        // A trunk to a vertical spine halfway, then a rounded elbow and a
        // straight run into each card.
        for target in targets {
            let end = CGPoint(x: target.minX - FlowArrow.gap, y: target.midY)
            let spine = (start.x + end.x) / 2
            let dy = end.y - start.y
            let radius = min(6, abs(dy) / 2, (end.x - start.x) / 4)
            path.move(to: start)
            if abs(dy) < 1 {
                path.addLine(to: end)
            } else {
                let direction: CGFloat = dy > 0 ? 1 : -1
                path.addLine(to: CGPoint(x: spine - radius, y: start.y))
                path.addQuadCurve(to: CGPoint(x: spine, y: start.y + direction * radius),
                                  control: CGPoint(x: spine, y: start.y))
                path.addLine(to: CGPoint(x: spine, y: end.y - direction * radius))
                path.addQuadCurve(to: CGPoint(x: spine + radius, y: end.y), control: CGPoint(x: spine, y: end.y))
                path.addLine(to: end)
            }
            path.addPath(Self.head(at: end))
        }
        return path
    }

    static func arrow(from start: CGPoint, to end: CGPoint) -> Path {
        var path = Path()
        path.move(to: start)
        path.addLine(to: end)
        path.addPath(head(at: end))
        return path
    }

    static func head(at end: CGPoint) -> Path {
        var path = Path()
        path.move(to: CGPoint(x: end.x - 4, y: end.y - 4))
        path.addLine(to: end)
        path.addLine(to: CGPoint(x: end.x - 4, y: end.y + 4))
        return path
    }
}
