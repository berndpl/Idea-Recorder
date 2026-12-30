import CoreGraphics
import CoreText
import Foundation

// MARK: - Rubric

/// The attributes a note visual varies along. Each lab variant is one
/// combination; its `brief` is the prompt a generator would follow.
struct VisualRubric: Codable, Equatable, Hashable, Sendable {
    enum TextAmount: String, Codable, CaseIterable, Identifiable, Sendable {
        case none, core, coreAndFew, more
        var id: String { rawValue }
        var title: String {
            switch self {
            case .none: "No terms"
            case .core: "Core term"
            case .coreAndFew: "Core + 3"
            case .more: "Core + topics + points"
            }
        }
        var brief: String {
            switch self {
            case .none: "Show no words at all, not even an integrated title; the arrangement alone carries the meaning."
            case .core: "Show only the core term, large."
            case .coreAndFew: "Show the core term prominently and at most three topic terms, smaller."
            case .more: "Show the core term, every topic term and the key-point terms, at most ten words."
            }
        }
        /// Words shown besides the core term or title, by default.
        var defaultExtraTerms: Int {
            switch self {
            case .none, .core: 0
            case .coreAndFew: 3
            case .more: 9
            }
        }
    }

    enum Typeface: String, Codable, CaseIterable, Identifiable, Sendable {
        case grotesk, condensed, serif, rounded, pixel, mono
        var id: String { rawValue }
        var title: String {
            switch self {
            case .grotesk: "Grotesk"
            case .condensed: "Condensed"
            case .serif: "Serif"
            case .rounded: "Rounded"
            case .pixel: "Pixel"
            case .mono: "Mono"
            }
        }
        var fontName: String {
            switch self {
            case .grotesk: "Helvetica-Bold"
            case .condensed: "DINCondensed-Bold"
            case .serif: "Georgia-Bold"
            case .rounded: "ArialRoundedMTBold"
            case .pixel: "Silom"
            case .mono: "Menlo-Bold"
            }
        }
        /// Point sizes that render cleanly at 1 bit: equal stems and the fewest
        /// edge pixels near the threshold, measured per face at 8–32 px. Caption,
        /// label, display and hero, smallest first; every size snaps to these.
        /// Captions keep a cap height of at least 7 px so they stay readable.
        var ramp: [Double] {
            switch self {
            case .grotesk: [11, 13, 18, 22, 26]
            case .condensed: [11, 14, 22, 26]
            case .serif: [12, 15, 19, 23]
            case .rounded: [11, 13, 17, 21, 25]
            case .pixel: [9, 12, 24]     // Silom's 12 px grid: 12 and 24 are near pixel-exact.
            case .mono: [10, 14, 18, 21, 25]
            }
        }

        enum Role: Int { case caption, label, display, hero }

        func size(_ role: Role) -> Double {
            switch role {
            case .caption: ramp[0]
            case .label: ramp[1]
            case .display: ramp[max(1, ramp.count - 2)]
            case .hero: ramp[ramp.count - 1]
            }
        }

        /// The next smaller size on the ramp, or nil at its foot.
        func smaller(than size: Double) -> Double? { ramp.last { $0 < size } }
    }

    enum Marks: String, Codable, CaseIterable, Identifiable, Sendable {
        case dots, lines, contours, halftone, hatching, flow, dither, terraces, chunky, voronoi, rings, waveform, sunburst, survey, overworld
        var id: String { rawValue }
        var title: String {
            switch self {
            case .dots: "Dot clusters"
            case .lines: "Connecting lines"
            case .contours: "Contour lines"
            case .halftone: "Halftone"
            case .hatching: "Hatching"
            case .flow: "Flow field"
            case .dither: "Ordered dither"
            case .terraces: "Dither terraces"
            case .chunky: "Chunky dither"
            case .voronoi: "Voronoi cells"
            case .rings: "Ripples"
            case .waveform: "Waveform"
            case .sunburst: "Sunburst"
            case .survey: "Survey"
            case .overworld: "Overworld"
            }
        }
        var brief: String {
            switch self {
            case .dots: "scattered dots, one cloud per key point, denser where the note dwells"
            case .lines: "thin lines linking each key point to its topic and each topic to the core"
            case .contours: "topographic contour lines around the clusters, like a map of the note"
            case .halftone: "a halftone dot screen whose dots grow where the note dwells"
            case .hatching: "hatched regions, one hatch direction per topic"
            case .flow: "short strokes circling the clusters like a flow field"
            case .dither: "an ordered-dither engraving: tone builds up where the note dwells"
            case .terraces: "terraced dither: the field stepped into five flat tones of ordered dither, no outlines"
            case .chunky: "a chunky ordered dither on a 2 × 2 px grid with a 4 × 4 matrix, coarse like an early handheld screen"
            case .voronoi: "Voronoi cells, one per key point, shaded by its weight"
            case .rings: "ripples, concentric rings around each key point, more rings for heavier points"
            case .waveform: "a voice waveform whose loud passages are the note's heavy key points"
            case .survey: "a survey sheet: 1 px contour terrain with a 2 px summit contour, dotted trails linking topics and key points, spot heights sized by weight"
            case .overworld: "a Game Boy overworld on an 8 × 8 tile grid: islands rise where the note dwells (shore, plains, woods, peaks), topics are towns, key points landmark sprites, dotted roads, the title on a framed sign under the castle"
            case .sunburst: "rays bursting from the core toward each key point, more and longer rays for heavier points"
            }
        }
    }

    enum Arrangement: String, Codable, CaseIterable, Identifiable, Sendable {
        case clusters, radial, strata, grid, timeline
        var id: String { rawValue }
        var title: String {
            switch self {
            case .clusters: "Free clusters"
            case .radial: "Radial"
            case .strata: "Strata"
            case .grid: "Grid"
            case .timeline: "Timeline"
            }
        }
        var brief: String {
            switch self {
            case .clusters: "freely placed clusters, sized by weight, so the distribution is visible"
            case .radial: "topics around the core, key points around their topic"
            case .strata: "horizontal bands, one per topic, thicker for heavier topics"
            case .grid: "a grid of topic cells"
            case .timeline: "a left-to-right line, topics as segments sized by weight"
            }
        }
    }

    enum Density: String, Codable, CaseIterable, Identifiable, Sendable {
        case sparse, balanced, dense
        var id: String { rawValue }
        var title: String { rawValue.capitalized }
        var factor: Double {
            switch self {
            case .sparse: 0.55
            case .balanced: 1
            case .dense: 1.7
            }
        }
    }

    enum TermStyle: String, Codable, CaseIterable, Identifiable, Sendable {
        case plain, inverse, boxed
        var id: String { rawValue }
        var title: String { rawValue.capitalized }
    }

    enum TitleTreatment: String, Codable, CaseIterable, Identifiable, Sendable {
        case integrated, pill, outlinePill, highlight, underline, none
        var id: String { rawValue }
        var title: String {
            switch self {
            case .integrated: "Integrated"
            case .pill: "Pill"
            case .outlinePill: "Outline pill"
            case .highlight: "Highlight bar"
            case .underline: "Underline"
            case .none: "No title"
            }
        }
        var brief: String {
            switch self {
            case .integrated: "inside the picture in place of the core term, as its most prominent words (two lines at most); show no separate core term"
            case .pill: "on a black pill at the bottom, white text"
            case .outlinePill: "in an outlined pill at the bottom"
            case .highlight: "on a full-width black bar at the bottom"
            case .underline: "at the bottom, underlined"
            case .none: "not at all"
            }
        }
    }

    var text: TextAmount
    var typeface: Typeface
    var marks: Marks
    var arrangement: Arrangement
    var density: Density
    var termStyle: TermStyle
    var title: TitleTreatment
    /// Longest term shown; longer single words are left out rather than cut.
    var maxTermCharacters: Int
    /// Words besides the core term or title: topics first, then key points.
    var extraTerms: Int = 3
    /// Key points drawn as clusters, heaviest first.
    var maxClusters: Int = 12
    /// Picks another layout for the same terms.
    var seed: Int = 0

    /// The prompt this combination stands for: content rules, then visual rules.
    var brief: String {
        """
        Name the note's core topic with one word of at most \(maxTermCharacters) characters. \
        Group its key points into two to four topics; name each topic and each key point with a single \
        word of at most \(maxTermCharacters) characters and weight it 1–3 by how much the note dwells on it. \
        \(text == .none ? text.brief : title == .integrated ? "Show the title in place of the core term." : "Show the core term prominently.") \
        \(extraTerms == 0 ? "Show no other words." : "Show at most \(extraTerms) other words, topics before key points.") \
        Draw at most \(maxClusters) key points. \
        Draw only \(marks.brief), arranged as \(arrangement.brief), \(density.rawValue) density. \
        \(text == .none && extraTerms == 0 && title != .integrated ? "" : "Set words in a \(typeface.title.lowercased()) face, only at \(typeface.ramp.map { String(Int($0)) }.joined(separator: ", ")) px. ")\
        Put the note's title \(title.brief). Black on white, 200 × 200 pixels, 1-bit.
        """
    }
}

extension VisualRubric {
    /// One line naming every attribute, for cards and feedback.
    var summary: String {
        [text.title, marks.title, arrangement.title, "\(density.title) density",
         text == .none ? nil : typeface.title, "title \(title.title.lowercased())",
         "\(extraTerms) extra terms", "\(maxClusters) clusters", seed == 0 ? nil : "layout \(seed)"]
            .compactMap { $0 }.joined(separator: " · ")
    }

    /// Stable across launches: the same rubric rated on any card counts once.
    var key: String {
        let encoder = JSONEncoder()
        encoder.outputFormatting = .sortedKeys
        return (try? encoder.encode(self)).map { String(decoding: $0, as: UTF8.self) } ?? brief
    }
}

/// A like or dislike from the lab, kept to steer the next iteration.
struct VisualFeedback: Codable, Hashable, Sendable {
    enum Verdict: String, Codable, Sendable { case like, dislike }
    var name: String
    var direction: String
    var rubric: VisualRubric
    var verdict: Verdict
    /// The recording it was judged on.
    var noteNumber: Int?
    var noteTitle: String?

    /// Paste-ready text: likes, dislikes, then the exact rubrics as JSON.
    static func payload(_ ratings: [VisualFeedback]) -> String {
        let liked = ratings.filter { $0.verdict == .like }, disliked = ratings.filter { $0.verdict == .dislike }
        func line(_ r: VisualFeedback) -> String {
            let on = r.noteNumber.map { n in " — on #\(n)\(r.noteTitle.map { " “\($0)”" } ?? "")" } ?? ""
            let label = r.direction.isEmpty ? r.name : "\(r.name) (\(r.direction))"
            return "- \(label): \(r.rubric.summary)\(on)"
        }
        var out = ["Visual Lab feedback — \(liked.count) liked, \(disliked.count) disliked"]
        if !liked.isEmpty { out += ["", "Liked"] + liked.map(line) }
        if !disliked.isEmpty { out += ["", "Disliked"] + disliked.map(line) }
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.sortedKeys, .withoutEscapingSlashes]
        let rows = ratings.compactMap { r -> String? in
            guard let json = try? encoder.encode(r.rubric) else { return nil }
            return "{\"verdict\":\"\(r.verdict.rawValue)\",\"name\":\(String(reflecting: r.name)),\"rubric\":\(String(decoding: json, as: UTF8.self))}"
        }
        if !rows.isEmpty { out += ["", "Rubrics", "```json", "[", rows.joined(separator: ",\n"), "]", "```"] }
        return out.joined(separator: "\n")
    }
}

struct VisualVariant: Identifiable, Hashable, Sendable {
    let id: String
    let name: String
    /// The direction it explores, e.g. "Less text".
    let direction: String
    let rubric: VisualRubric

    private static func rubric(_ text: VisualRubric.TextAmount, _ typeface: VisualRubric.Typeface,
                               _ marks: VisualRubric.Marks, _ arrangement: VisualRubric.Arrangement,
                               density: VisualRubric.Density = .balanced, title: VisualRubric.TitleTreatment = .integrated,
                               extras: Int? = nil, clusters: Int = 12) -> VisualRubric {
        VisualRubric(text: text, typeface: typeface, marks: marks, arrangement: arrangement, density: density,
                     termStyle: .plain, title: title, maxTermCharacters: 10,
                     extraTerms: extras ?? text.defaultExtraTerms, maxClusters: clusters)
    }

    /// The directions you picked: each is shown with every text option.
    static let favorites: [VisualVariant] = [
        .init(id: "topography", name: "Topography", direction: "Contour lines",
              rubric: rubric(.core, .condensed, .contours, .clusters)),
        .init(id: "halftone", name: "Halftone", direction: "Dot screen",
              rubric: rubric(.core, .grotesk, .halftone, .clusters)),
        .init(id: "constellation", name: "Constellation", direction: "Star chart",
              rubric: rubric(.core, .serif, .lines, .radial, extras: 4, clusters: 10)),
        .init(id: "dither", name: "Dither", direction: "Ordered dither",
              rubric: rubric(.core, .serif, .dither, .clusters, density: .dense)),
        .init(id: "burst", name: "Burst", direction: "Sunburst rays",
              rubric: rubric(.coreAndFew, .condensed, .sunburst, .radial, extras: 4)),
    ]

    /// The favourite with another text option, keeping everything else.
    func with(_ text: VisualRubric.TextAmount) -> VisualVariant {
        var rubric = rubric
        rubric.text = text
        rubric.extraTerms = text.defaultExtraTerms
        return VisualVariant(id: "\(id)-\(text.rawValue)", name: name, direction: text.title, rubric: rubric)
    }

    /// Bolder experiments, often crossing two favourites.
    static let newDirections: [VisualVariant] = [
        .init(id: "survey", name: "Survey", direction: "Art director's #1",
              rubric: rubric(.coreAndFew, .grotesk, .survey, .clusters, extras: 3)),
        .init(id: "overworld", name: "Overworld", direction: "Game developer's #1",
              rubric: rubric(.coreAndFew, .pixel, .overworld, .clusters, extras: 3, clusters: 10)),
        .init(id: "terraces", name: "Terraces", direction: "Dither × topography",
              rubric: rubric(.coreAndFew, .condensed, .terraces, .clusters, extras: 3)),
        .init(id: "chunky", name: "Chunky dither", direction: "Dither × pixel font",
              rubric: rubric(.coreAndFew, .pixel, .chunky, .clusters, extras: 2)),
        .init(id: "ripples", name: "Ripples", direction: "Sound rings",
              rubric: rubric(.coreAndFew, .rounded, .rings, .clusters, extras: 2, clusters: 8)),
        .init(id: "voice", name: "Voice", direction: "The note as a waveform",
              rubric: rubric(.coreAndFew, .grotesk, .waveform, .timeline, extras: 4)),
        .init(id: "cells", name: "Cells", direction: "Voronoi territories",
              rubric: rubric(.coreAndFew, .mono, .voronoi, .clusters, extras: 4, clusters: 9)),
    ]

    /// The first round, kept for comparison.
    static let earlier: [VisualVariant] = [
        .init(id: "clusters", name: "Clusters", direction: "Dots · pill",
              rubric: rubric(.coreAndFew, .grotesk, .dots, .clusters, title: .pill)),
        .init(id: "one-word", name: "One word", direction: "Less text",
              rubric: rubric(.core, .serif, .dots, .clusters, density: .sparse, title: .highlight)),
        .init(id: "word-cloud", name: "Word cloud", direction: "More text",
              rubric: rubric(.more, .condensed, .dots, .clusters, density: .sparse, title: .pill)),
        .init(id: "silent", name: "Silent", direction: "No text",
              rubric: rubric(.none, .grotesk, .dots, .clusters, density: .dense, title: .none)),
        .init(id: "hatched", name: "Hatched", direction: "Pattern",
              rubric: rubric(.coreAndFew, .rounded, .hatching, .strata, title: .outlinePill)),
        .init(id: "flow", name: "Flow", direction: "Flow field",
              rubric: rubric(.none, .grotesk, .flow, .clusters, title: .highlight)),
    ]

    static let presets = favorites + newDirections + earlier

    /// `count` variations of `rubric`, each changing one or two attributes.
    static func variations(of rubric: VisualRubric, count: Int, round: Int) -> [VisualVariant] {
        var random = SeededRandom(seed: "variations-\(round)")
        func pick<T>(_ all: [T]) -> T { all[Int(random.next() * Double(all.count)) % all.count] }
        var results: [VisualVariant] = []
        var seen: Set<VisualRubric> = [rubric]
        var attempts = 0
        while results.count < count && attempts < count * 20 {
            attempts += 1
            var next = rubric
            var changed: [String] = []
            for _ in 0..<(random.next() < 0.5 ? 1 : 2) {
                switch Int(random.next() * 7) {
                case 0, 1: next.marks = pick(VisualRubric.Marks.allCases); changed.append(next.marks.title)
                case 2: next.typeface = pick(VisualRubric.Typeface.allCases); changed.append(next.typeface.title)
                case 3: next.arrangement = pick(VisualRubric.Arrangement.allCases); changed.append(next.arrangement.title)
                case 4: next.density = pick(VisualRubric.Density.allCases); changed.append("\(next.density.title) density")
                case 5: next.extraTerms = pick([0, 1, 2, 3, 4, 6, 9]); changed.append("\(next.extraTerms) extra terms")
                case 6: next.maxClusters = pick([4, 6, 8, 10, 12, 16]); changed.append("\(next.maxClusters) clusters")
                default: next.seed += 1 + Int(random.next() * 50); changed.append("new layout")
                }
            }
            guard seen.insert(next).inserted else { continue }
            results.append(VisualVariant(id: "variation-\(round)-\(results.count)", name: "Variation \(results.count + 1)",
                                         direction: changed.joined(separator: " · "), rubric: next))
        }
        return results
    }

    /// Anything goes: a random rubric.
    static func surprise(round: Int) -> VisualRubric {
        var random = SeededRandom(seed: "surprise-\(round)")
        func pick<T>(_ all: [T]) -> T { all[Int(random.next() * Double(all.count)) % all.count] }
        let text = pick(VisualRubric.TextAmount.allCases)
        let marks = pick(VisualRubric.Marks.allCases)
        return rubric(text, pick(VisualRubric.Typeface.allCases), marks, pick(VisualRubric.Arrangement.allCases),
                      density: pick(VisualRubric.Density.allCases), title: pick([.integrated, .integrated, .pill, .underline]),
                      extras: pick([0, 2, 3, 4, 6]), clusters: pick([6, 8, 10, 12, 16]))
        .seeded(round)
    }
}

extension VisualRubric {
    func seeded(_ seed: Int) -> VisualRubric {
        var copy = self
        copy.seed = seed
        return copy
    }
}

// MARK: - Semantics

/// What a note is about, as single words: a core term and topics that
/// gather its key points. Every key point becomes a cluster in the visual.
struct VisualSemantics: Codable, Equatable, Sendable {
    struct Point: Codable, Equatable, Sendable {
        var term: String
        var weight: Int
    }

    struct Topic: Codable, Equatable, Sendable {
        var term: String
        var weight: Int
        var points: [Point]
    }

    var core: String
    var topics: [Topic]
    var source: String
    var madeBy: String

    /// Keeps the first word, without punctuation; weights 1–3; drops empty
    /// and repeated terms.
    func cleaned() -> VisualSemantics {
        var seen = Set<String>()
        func word(_ text: String) -> String {
            let first = text.split(whereSeparator: \.isWhitespace).first.map(String.init) ?? ""
            return first.trimmingCharacters(in: .punctuationCharacters.union(.symbols))
        }
        func unique(_ text: String) -> String? {
            let term = word(text)
            guard !term.isEmpty, seen.insert(term.lowercased()).inserted else { return nil }
            return term.prefix(1).uppercased() + term.dropFirst()
        }
        let core = unique(self.core) ?? word(self.core)
        let topics = self.topics.prefix(4).compactMap { topic -> Topic? in
            guard let term = unique(topic.term) else { return nil }
            let points = topic.points.prefix(4).compactMap { point in
                unique(point.term).map { Point(term: $0, weight: min(max(point.weight, 1), 3)) }
            }
            return Topic(term: term, weight: min(max(topic.weight, 1), 3),
                         points: points.isEmpty ? [Point(term: term, weight: topic.weight)] : points)
        }
        return VisualSemantics(core: core, topics: topics, source: source, madeBy: madeBy)
    }

    private static let stopWords: Set<String> = [
        "the", "and", "with", "that", "this", "from", "into", "their", "there", "about", "which", "while",
        "should", "would", "could", "being", "using", "when", "where", "more", "less", "very",
        "der", "die", "das", "und", "mit", "eine", "einen", "einer", "nicht", "wird", "werden", "sollte",
    ]

    /// Without a generator: topics from the mind-map branches, key points
    /// from the takeaways' longest words.
    static func fromInsights(_ insights: NoteInsights) -> VisualSemantics {
        let words = insights.takeaways.flatMap { takeaway in
            takeaway.split(whereSeparator: { !$0.isLetter }).map(String.init)
                .filter { $0.count > 4 && !stopWords.contains($0.lowercased()) }
                .sorted { $0.count > $1.count }
                .prefix(3)
        }
        let branches = insights.mindMapBranches ?? [insights.topic]
        let topics = branches.prefix(4).enumerated().map { index, branch in
            let points = stride(from: index, to: words.count, by: max(1, min(branches.count, 4)))
                .map { Point(term: words[$0], weight: 1 + ($0 % 3 == 0 ? 1 : 0)) }
            return Topic(term: branch, weight: max(1, 3 - index), points: points)
        }
        return VisualSemantics(core: insights.mindMapCenter ?? insights.title, topics: topics,
                               source: insights.source, madeBy: "From insights").cleaned()
    }
}

// MARK: - Renderer

/// A 1-bit 200 × 200 raster in screen coordinates (y down), like the panel.
struct LabCanvas {
    static let side = 200
    private(set) var pixels = [UInt8](repeating: 255, count: side * side)
    private(set) var occupied: [CGRect] = []

    func isBlack(_ x: Int, _ y: Int) -> Bool {
        x >= 0 && y >= 0 && x < Self.side && y < Self.side && pixels[y * Self.side + x] == 0
    }

    mutating func set(_ x: Int, _ y: Int, _ black: Bool = true) {
        guard x >= 0, y >= 0, x < Self.side, y < Self.side else { return }
        pixels[y * Self.side + x] = black ? 0 : 255
    }

    mutating func fillCircle(_ cx: Double, _ cy: Double, _ r: Double, black: Bool = true) {
        let r2 = r * r
        for y in Int((cy - r).rounded(.down))...Int((cy + r).rounded(.up)) {
            for x in Int((cx - r).rounded(.down))...Int((cx + r).rounded(.up)) {
                let dx = Double(x) - cx, dy = Double(y) - cy
                if dx * dx + dy * dy <= r2 { set(x, y, black) }
            }
        }
    }

    mutating func fillRect(_ rect: CGRect, black: Bool = true) {
        for y in Int(rect.minY)..<Int(rect.maxY) { for x in Int(rect.minX)..<Int(rect.maxX) { set(x, y, black) } }
    }

    mutating func line(_ x0: Double, _ y0: Double, _ x1: Double, _ y1: Double, width: Double = 1) {
        let steps = max(1, Int(max(abs(x1 - x0), abs(y1 - y0)).rounded(.up)))
        for step in 0...steps {
            let t = Double(step) / Double(steps)
            let x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t
            if width <= 1 { set(Int(x.rounded()), Int(y.rounded())) } else { fillCircle(x, y, width / 2) }
        }
    }

    mutating func strokeCircle(_ cx: Double, _ cy: Double, _ r: Double) {
        let steps = max(12, Int(r * 7))
        for step in 0..<steps {
            let angle = Double(step) / Double(steps) * 2 * .pi
            set(Int((cx + cos(angle) * r).rounded()), Int((cy + sin(angle) * r).rounded()))
        }
    }

    /// The status indicator's capsule: semicircular caps, straight sides.
    mutating func capsule(_ rect: CGRect, filled: Bool, black: Bool = true) {
        let radius = Int(rect.height) / 2
        let left = Int(rect.minX) + radius, right = Int(rect.maxX) - 1 - radius, cy = Int(rect.minY) + radius
        for y in Int(rect.minY)..<Int(rect.maxY) {
            for x in Int(rect.minX)..<Int(rect.maxX) {
                let dx = x < left ? x - left : x > right ? x - right : 0, dy = y - cy
                let d = dx * dx + dy * dy
                guard d <= radius * (radius + 1) else { continue }
                if filled || d > (radius - 1) * radius { set(x, y, black) }
            }
        }
    }

    static func measure(_ text: String, font: CTFont) -> CGSize {
        let line = CTLineCreateWithAttributedString(attributed(text, font: font))
        var ascent: CGFloat = 0, descent: CGFloat = 0
        let width = CTLineGetTypographicBounds(line, &ascent, &descent, nil)
        return CGSize(width: ceil(width), height: ceil(ascent + descent))
    }

    private static func attributed(_ text: String, font: CTFont) -> NSAttributedString {
        NSAttributedString(string: text, attributes: [
            NSAttributedString.Key(kCTFontAttributeName as String): font,
            NSAttributedString.Key(kCTForegroundColorFromContextAttributeName as String): true,
        ])
    }

    /// Draws `text` centred on (cx, cy). Returns the frame it took, or nil
    /// when it would overlap a label already placed or leave the frame.
    @discardableResult
    mutating func text(_ text: String, font: CTFont, cx: Double, cy: Double, black: Bool = true,
                       backing: Int = 0, force: Bool = false) -> CGRect? {
        let line = CTLineCreateWithAttributedString(Self.attributed(text, font: font))
        var ascent: CGFloat = 0, descent: CGFloat = 0
        let width = ceil(CTLineGetTypographicBounds(line, &ascent, &descent, nil))
        let capHeight = CTFontGetCapHeight(font)
        let left = (cx - width / 2).rounded()
        // Centre the capitals: they carry the word's visual weight.
        let baseline = (cy + capHeight / 2).rounded()
        let frame = CGRect(x: left - CGFloat(backing), y: baseline - ascent - CGFloat(backing),
                           width: width + CGFloat(2 * backing), height: ascent + descent + CGFloat(2 * backing))
        let bounds = CGRect(x: 1, y: 1, width: Self.side - 2, height: Self.side - 2)
        if !force && (!bounds.contains(frame) || occupied.contains(where: { $0.intersects(frame) })) { return nil }
        occupied.append(frame)
        if backing > 0 { fillRect(frame.integral, black: !black) }

        let w = Int(width) + 4, h = Int(ceil(ascent + descent)) + 4
        guard let context = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w,
                                      space: CGColorSpaceCreateDeviceGray(),
                                      bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return frame }
        context.setFillColor(gray: 1, alpha: 1)
        context.fill(CGRect(x: 0, y: 0, width: w, height: h))
        context.setFillColor(gray: 0, alpha: 1)
        context.setAllowsFontSmoothing(false)
        context.textPosition = CGPoint(x: 2, y: 2 + descent)
        CTLineDraw(line, context)
        guard let data = context.data?.assumingMemoryBound(to: UInt8.self) else { return frame }
        // Memory rows run top-down; anything at least half dark is ink.
        let top = Int(baseline - ascent) - 2
        for row in 0..<h {
            for column in 0..<w where data[row * w + column] < 128 {
                set(Int(left) - 2 + column, top + row, black)
            }
        }
        return frame
    }

    mutating func reserve(_ rect: CGRect) { occupied.append(rect) }

    /// Black pixels inside `rect`: how much drawing a label there would erase.
    func ink(in rect: CGRect) -> Int {
        let r = rect.integral
        var count = 0
        for y in Int(r.minY)..<Int(r.maxY) { for x in Int(r.minX)..<Int(r.maxX) where isBlack(x, y) { count += 1 } }
        return count
    }

    /// Whether `rect` stays in the frame without overlapping a placed label.
    func isFree(_ rect: CGRect) -> Bool {
        CGRect(x: 1, y: 1, width: Self.side - 2, height: Self.side - 2).contains(rect)
            && !occupied.contains { $0.intersects(rect) }
    }

    /// Whether `text` fits at (cx, cy) without leaving the frame or overlapping a placed label.
    func canPlace(_ text: String, font: CTFont, cx: Double, cy: Double, backing: Int = 0) -> Bool {
        let frame = Self.frame(text, font: font, cx: cx, cy: cy, backing: backing)
        return CGRect(x: 1, y: 1, width: Self.side - 2, height: Self.side - 2).contains(frame)
            && !occupied.contains { $0.intersects(frame) }
    }

    private static func frame(_ text: String, font: CTFont, cx: Double, cy: Double, backing: Int) -> CGRect {
        let line = CTLineCreateWithAttributedString(attributed(text, font: font))
        var ascent: CGFloat = 0, descent: CGFloat = 0
        let width = ceil(CTLineGetTypographicBounds(line, &ascent, &descent, nil))
        let left = (cx - width / 2).rounded(), baseline = (cy + CTFontGetCapHeight(font) / 2).rounded()
        return CGRect(x: left - CGFloat(backing), y: baseline - ascent - CGFloat(backing),
                      width: width + CGFloat(2 * backing), height: ascent + descent + CGFloat(2 * backing))
    }

    func image() -> CGImage? {
        let data = Data(pixels) as CFData
        guard let provider = CGDataProvider(data: data) else { return nil }
        return CGImage(width: Self.side, height: Self.side, bitsPerComponent: 8, bitsPerPixel: 8,
                       bytesPerRow: Self.side, space: CGColorSpaceCreateDeviceGray(),
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.none.rawValue),
                       provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
    }
}

/// Deterministic per note, so variants share one layout.
struct SeededRandom {
    private var state: UInt64
    init(seed: String) {
        var hash: UInt64 = 0xcbf29ce484222325
        for byte in seed.utf8 { hash = (hash ^ UInt64(byte)) &* 0x100000001b3 }
        state = hash
    }
    mutating func next() -> Double {
        state &+= 0x9E3779B97F4A7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58476D1CE4E5B9
        z = (z ^ (z >> 27)) &* 0x94D049BB133111EB
        return Double((z ^ (z >> 31)) >> 11) / Double(1 << 53)
    }
    mutating func range(_ low: Double, _ high: Double) -> Double { low + (high - low) * next() }
    /// Roughly normal, from the sum of three uniforms.
    mutating func gaussian() -> Double { (next() + next() + next() - 1.5) * 2 }
}

enum VisualLabRenderer {
    struct Cluster {
        var x: Double, y: Double, weight: Double, spread: Double, term: String, topic: Int
    }

    struct Layout {
        var core: (x: Double, y: Double)
        var topics: [(x: Double, y: Double, weight: Double, term: String)]
        var points: [Cluster]
        var area: CGRect
    }

    /// Only the `limit` heaviest key points; topics left without any drop out.
    static func trimmed(_ semantics: VisualSemantics, to limit: Int) -> VisualSemantics {
        let ranked = semantics.topics.enumerated().flatMap { topic in
            topic.element.points.enumerated().map { (topic: topic.offset, point: $0.offset, weight: $0.element.weight) }
        }.sorted { ($0.weight, -$0.topic) > ($1.weight, -$1.topic) }
        let kept = Set(ranked.prefix(max(1, limit)).map { "\($0.topic).\($0.point)" })
        var copy = semantics
        copy.topics = semantics.topics.enumerated().compactMap { index, topic in
            var topic = topic
            topic.points = topic.points.enumerated().filter { kept.contains("\(index).\($0.offset)") }.map(\.element)
            return topic.points.isEmpty ? nil : topic
        }
        return copy
    }

    static func render(_ semantics: VisualSemantics, title: String, rubric: VisualRubric) -> CGImage? {
        let semantics = trimmed(semantics, to: rubric.maxClusters)
        var canvas = LabCanvas()
        let titleBand = drawTitle(&canvas, title: title, rubric: rubric)
        let area = CGRect(x: 6, y: 6, width: 188, height: titleBand - 12)
        let seed = semantics.source + (rubric.seed == 0 ? "" : "#\(rubric.seed)")
        let layout = layout(semantics, rubric: rubric, area: area, seed: seed)
        drawMarks(&canvas, marks: rubric.marks, layout: layout, rubric: rubric, seed: seed)
        drawTerms(&canvas, semantics: semantics, title: title, layout: layout, rubric: rubric)
        return canvas.image()
    }

    // MARK: Title

    /// Draws the title at the bottom; returns the top of its band.
    private static func drawTitle(_ canvas: inout LabCanvas, title: String, rubric: VisualRubric) -> Double {
        guard rubric.title != .none, rubric.title != .integrated, !title.isEmpty else { return 200 }
        let maxWidth: Double = rubric.title == .highlight ? 184 : 172
        var text = title
        var font = CTFontCreateWithName(rubric.typeface.fontName as CFString, rubric.typeface.size(.label), nil)
        if LabCanvas.measure(text, font: font).width > maxWidth {
            font = CTFontCreateWithName(rubric.typeface.fontName as CFString, rubric.typeface.size(.caption), nil)
        }
        while LabCanvas.measure(text, font: font).width > maxWidth && text.count > 2 {
            text = String(text.dropLast(2)) + "…"
        }
        let width = LabCanvas.measure(text, font: font).width
        let height: Double = 22, bottom: Double = 194, cy = bottom - height / 2
        switch rubric.title {
        case .pill:
            canvas.capsule(CGRect(x: (100 - (width + 18) / 2).rounded(), y: bottom - height, width: width + 18,
                                  height: height), filled: true)
            canvas.text(text, font: font, cx: 100, cy: cy, black: false, force: true)
        case .outlinePill:
            canvas.capsule(CGRect(x: (100 - (width + 18) / 2).rounded(), y: bottom - height, width: width + 18,
                                  height: height), filled: false)
            canvas.text(text, font: font, cx: 100, cy: cy, force: true)
        case .highlight:
            canvas.fillRect(CGRect(x: 0, y: 200 - 28, width: 200, height: 28))
            canvas.text(text, font: font, cx: 100, cy: 186, black: false, force: true)
            return 200 - 28
        case .underline:
            canvas.text(text, font: font, cx: 100, cy: cy - 2, force: true)
            canvas.fillRect(CGRect(x: (100 - width / 2).rounded(), y: bottom - 3, width: width, height: 2))
        case .none, .integrated:
            break
        }
        return bottom - height
    }

    // MARK: Layout

    private static func layout(_ semantics: VisualSemantics, rubric: VisualRubric, area: CGRect, seed: String) -> Layout {
        var random = SeededRandom(seed: seed)
        let topics = semantics.topics.isEmpty
            ? [VisualSemantics.Topic(term: semantics.core, weight: 2, points: [.init(term: semantics.core, weight: 2)])]
            : semantics.topics
        let mass = topics.map { Double($0.points.reduce(0) { $0 + $1.weight }) + Double($0.weight) }
        let total = mass.reduce(0, +)
        let unit = sqrt(area.width * area.height / max(total, 1)) // Area per unit of weight.
        var centers: [(x: Double, y: Double)] = []
        let radii = mass.map { min(sqrt($0) * unit * 0.42, min(area.width, area.height) * 0.36) }

        switch rubric.arrangement {
        case .clusters:
            // Best-candidate sampling: each topic as far from the others as it can be.
            for radius in radii {
                var best = (x: Double(area.midX), y: Double(area.midY)), bestScore = -Double.infinity
                for _ in 0..<40 {
                    let inset = min(radius * 0.7, min(area.width, area.height) / 2 - 1)
                    let candidate = (x: random.range(area.minX + inset, area.maxX - inset),
                                     y: random.range(area.minY + inset, area.maxY - inset))
                    let score = centers.indices.map { i in
                        hypot(candidate.x - centers[i].x, candidate.y - centers[i].y) - radii[i] - radius
                    }.min() ?? 0
                    if score > bestScore { bestScore = score; best = candidate }
                }
                centers.append(best)
            }
        case .radial:
            let ring = min(area.width, area.height) * (rubric.marks == .lines ? 0.26 : 0.33)
            for index in topics.indices {
                let angle = -Double.pi / 2 + Double(index) * 2 * .pi / Double(topics.count) + 0.3
                centers.append((area.midX + cos(angle) * ring, area.midY + sin(angle) * ring))
            }
        case .strata:
            var y = area.minY
            for m in mass {
                let height = area.height * m / total
                centers.append((area.midX, y + height / 2))
                y += height
            }
        case .timeline:
            // Topic labels sit under the line; its segments span their weight.
            var x = area.minX
            for m in mass {
                let width = area.width * m / total
                centers.append((x + width / 2, area.maxY - 10))
                x += width
            }
        case .grid:
            let columns = topics.count > 2 ? 2 : 1
            let rows = Int(ceil(Double(topics.count) / Double(columns)))
            for index in topics.indices {
                let column = index % columns, row = index / columns
                centers.append((area.minX + area.width * (Double(column) + 0.5) / Double(columns),
                                area.minY + area.height * (Double(row) + 0.5) / Double(rows)))
            }
        }

        var points: [Cluster] = []
        for (index, topic) in topics.enumerated() {
            let center = centers[index], radius = radii[index]
            for (pointIndex, point) in topic.points.enumerated() {
                let spread = 5 + Double(point.weight) * 3.5
                var x = center.x, y = center.y
                if rubric.arrangement == .timeline {
                    let width = area.width * mass[index] / total
                    x = center.x - width / 2 + width * (Double(pointIndex) + 0.5) / Double(topic.points.count)
                    y = area.midY + 8
                } else if rubric.arrangement == .strata {
                    let band = area.height * mass[index] / total
                    x = area.minX + area.width * (Double(pointIndex) + 0.5) / Double(topic.points.count)
                        + random.gaussian() * 6
                    y = center.y + random.gaussian() * band * 0.15
                } else if rubric.arrangement == .radial {
                    // Fan outward, away from the core, so links never double back.
                    let outward = atan2(center.y - area.midY, center.x - area.midX)
                    let fan = topic.points.count == 1 ? 0.0
                        : (Double(pointIndex) / Double(topic.points.count - 1) - 0.5) * 1.6
                    let distance = 20 + Double(point.weight) * 4 + random.range(0, 6)
                    x += cos(outward + fan) * distance
                    y += sin(outward + fan) * distance
                } else if topic.points.count > 1 {
                    let angle = Double(pointIndex) * 2 * .pi / Double(topic.points.count) + random.range(0, 2 * .pi)
                    let distance = radius * random.range(0.35, 0.65)
                    x += cos(angle) * distance
                    y += sin(angle) * distance
                }
                x = min(max(x, area.minX + spread), area.maxX - spread)
                y = min(max(y, area.minY + spread), area.maxY - spread)
                points.append(Cluster(x: x, y: y, weight: Double(point.weight), spread: spread,
                                      term: point.term, topic: index))
            }
        }
        let heaviest = mass.indices.max { mass[$0] < mass[$1] } ?? 0
        let core = rubric.arrangement == .timeline ? (x: area.midX, y: area.minY + 18)
            : rubric.arrangement == .radial || rubric.arrangement == .grid ? (x: area.midX, y: area.midY) : centers[heaviest]
        return Layout(core: core,
                      topics: topics.indices.map { (centers[$0].x, centers[$0].y, mass[$0], topics[$0].term) },
                      points: points, area: area)
    }

    /// How much the note dwells near (x, y): 0…1.
    private static func field(_ layout: Layout, density: Double) -> (Double, Double) -> Double {
        let points = layout.points
        let peak = points.map(\.weight).max() ?? 1
        return { x, y in
            var sum = 0.0
            for p in points {
                let sigma = p.spread * 1.6 * (0.8 + 0.2 * density)
                let dx = x - p.x, dy = y - p.y
                sum += p.weight / peak * exp(-(dx * dx + dy * dy) / (2 * sigma * sigma))
            }
            return min(sum, 1)
        }
    }

    // MARK: Marks

    private static let bayer: [[Double]] = {
        let base = [[0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26], [12, 44, 4, 36, 14, 46, 6, 38],
                    [60, 28, 52, 20, 62, 30, 54, 22], [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25],
                    [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21]]
        return base.map { $0.map { (Double($0) + 0.5) / 64 } }
    }()

    private static let bayer4: [[Double]] = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
        .map { $0.map { (Double($0) + 0.5) / 16 } }

    // MARK: Survey (art director)

    private static func drawSurvey(_ canvas: inout LabCanvas, layout: Layout, field f: (Double, Double) -> Double,
                                   sparse: Bool) {
        let area = layout.area
        let levels = 7.0, summit = sparse ? 0.65 : 0.72
        for y in Int(area.minY)..<Int(area.maxY) {
            for x in Int(area.minX)..<Int(area.maxX) {
                let here = f(Double(x), Double(y)), right = f(Double(x + 1), Double(y)), down = f(Double(x), Double(y + 1))
                let level = floor(here * levels)
                if level != floor(right * levels) || level != floor(down * levels) { canvas.set(x, y) }
                // The summit's own contour is drawn 2 px wide.
                if (here > summit) != (right > summit) || (here > summit) != (down > summit) {
                    canvas.set(x, y); canvas.set(x + 1, y); canvas.set(x, y + 1)
                }
            }
        }
        // Dotted trails: summit to topics, topics to their key points.
        func trail(_ a: (Double, Double), _ b: (Double, Double)) {
            let n = Int(hypot(b.0 - a.0, b.1 - a.1) / 3)
            guard n > 1 else { return }
            for i in 1..<n {
                let t = Double(i) / Double(n)
                canvas.set(Int((a.0 + (b.0 - a.0) * t).rounded()), Int((a.1 + (b.1 - a.1) * t).rounded()))
            }
        }
        for topic in layout.topics { trail((layout.core.x, layout.core.y), (topic.x, topic.y)) }
        for p in layout.points { trail((layout.topics[p.topic].x, layout.topics[p.topic].y), (p.x, p.y)) }
        // Spot heights: a disc in a white ring, larger for heavier points.
        for p in layout.points {
            canvas.fillCircle(p.x, p.y, 3 + p.weight, black: false)
            canvas.fillCircle(p.x, p.y, 1 + p.weight)
        }
    }

    // MARK: Overworld (game developer)

    private static let tree = ["..#..", ".###.", "#####", "..#..", "..#.."]
    private static let peak = ["...#...", "..###..", ".##.##.", "##...##", "#.....#", "#######"]
    private static let hut = ["...##...", "..####..", ".######.", "########", ".#....#.", ".#.##.#.", ".#.##.#.", ".######."]
    private static let tower = ["#.#..#.#", "########", ".######.", ".#....#.", ".#.##.#.", ".#....#.", ".#....#.", ".######."]
    private static let castle = ["#.#..#.#", "###..###", "########", "#.#..#.#", "########", "##.##.##", "##.##.##", "########"]

    static func snap(_ v: Double) -> Double { (v / 8).rounded(.down) * 8 }

    private static func sprite(_ canvas: inout LabCanvas, _ rows: [String], _ x: Double, _ y: Double, scale k: Double = 1) {
        for (r, row) in rows.enumerated() {
            for (c, ch) in row.enumerated() where ch == "#" {
                canvas.fillRect(CGRect(x: x + Double(c) * k, y: y + Double(r) * k, width: k, height: k))
            }
        }
    }

    private static func drawOverworld(_ canvas: inout LabCanvas, layout: Layout, field f: (Double, Double) -> Double) {
        let area = layout.area
        func level(_ v: Double) -> Int { [0.26, 0.4, 0.58, 0.8].filter { v >= $0 }.count }
        func land(_ x: Double, _ y: Double) -> Bool { f(x, y) >= 0.26 }
        // 1. Terrain tiles, every texture on the 8 × 8 grid.
        for ty in 0..<25 {
            for tx in 0..<25 {
                let x = Double(tx * 8), y = Double(ty * 8)
                guard area.contains(CGPoint(x: x + 4, y: y + 4)) else { continue }
                switch level(f(x + 4, y + 4)) {
                case 0:
                    // Waves on alternate tiles only, so the sea stays calm.
                    if (tx + ty) % 2 == 0, land(x + 4, y - 4) || land(x + 4, y + 12) || land(x - 4, y + 4) || land(x + 12, y + 4) {
                        canvas.set(Int(x) + 2, Int(y) + 4); canvas.set(Int(x) + 3, Int(y) + 3); canvas.set(Int(x) + 4, Int(y) + 4)
                    }
                case 1: canvas.set(Int(x) + 4, Int(y) + 4)
                case 2: for (dx, dy) in [(1, 1), (5, 1), (3, 5), (7, 5)] { canvas.set(Int(x) + dx, Int(y) + dy) }
                case 3: sprite(&canvas, tree, x + 1, y + 2)
                default: sprite(&canvas, peak, x, y + 1)
                }
            }
        }
        // 2. The coastline, the one line not on the grid.
        for y in Int(area.minY) + 1..<Int(area.maxY) - 1 {
            for x in Int(area.minX) + 1..<Int(area.maxX) - 1 where land(Double(x), Double(y)) {
                let dx = Double(x), dy = Double(y)
                if !land(dx + 1, dy) || !land(dx - 1, dy) || !land(dx, dy + 1) || !land(dx, dy - 1) { canvas.set(x, y) }
            }
        }
        // 3. Dotted roads; a sparse ferry line over the sea.
        func road(_ a: (Double, Double), _ b: (Double, Double)) {
            let n = Int(max(abs(b.0 - a.0), abs(b.1 - a.1)))
            for i in 0...max(n, 1) {
                let t = Double(i) / Double(max(n, 1))
                let x = a.0 + (b.0 - a.0) * t, y = a.1 + (b.1 - a.1) * t
                if land(x, y) ? i % 4 < 2 : i % 4 == 0 { canvas.set(Int(x), Int(y)) }
            }
        }
        let core = (snap(layout.core.x) + 8, snap(layout.core.y) + 8)
        for p in layout.points { road((snap(p.x) + 4, snap(p.y) + 4), (snap(layout.topics[p.topic].x) + 4, snap(layout.topics[p.topic].y) + 4)) }
        for topic in layout.topics { road((snap(topic.x) + 4, snap(topic.y) + 4), core) }
        // 4. Sprites on cleared tiles: landmarks, towns, the castle.
        for p in layout.points {
            let k: Double = p.weight >= 3 ? 2 : 1, x = snap(p.x), y = snap(p.y)
            canvas.fillRect(CGRect(x: x - 1, y: y - 1, width: 8 * k + 2, height: 8 * k + 2), black: false)
            sprite(&canvas, p.weight >= 2 ? tower : hut, x, y, scale: k)
        }
        for topic in layout.topics {
            let x = snap(topic.x), y = snap(topic.y), two = topic.weight >= 6
            canvas.fillRect(CGRect(x: x - 1, y: y - 1, width: two ? 18 : 10, height: 10), black: false)
            sprite(&canvas, hut, x, y)
            if two { sprite(&canvas, hut, x + 8, y) }
        }
        let cx = snap(layout.core.x), cy = snap(layout.core.y)
        canvas.fillRect(CGRect(x: cx - 2, y: cy - 2, width: 20, height: 20), black: false)
        sprite(&canvas, castle, cx, cy, scale: 2)
    }

    private static func drawMarks(_ canvas: inout LabCanvas, marks: VisualRubric.Marks, layout: Layout,
                                  rubric: VisualRubric, seed: String) {
        var random = SeededRandom(seed: seed + marks.rawValue)
        let density = rubric.density.factor
        let f = field(layout, density: density)
        let area = layout.area
        func inside(_ x: Int, _ y: Int) -> Bool { area.contains(CGPoint(x: x, y: y)) }

        switch marks {
        case .survey:
            drawSurvey(&canvas, layout: layout, field: f, sparse: rubric.extraTerms == 0)
        case .overworld:
            drawOverworld(&canvas, layout: layout, field: f)
        case .dither:
            for y in Int(area.minY)..<Int(area.maxY) {
                for x in Int(area.minX)..<Int(area.maxX) where f(Double(x), Double(y)) * min(1.2, density) > bayer[y % 8][x % 8] {
                    canvas.set(x, y)
                }
            }
        case .terraces:
            // Five flat tones, so the field reads as stepped terrain.
            let steps = 5.0
            func step(_ v: Double) -> Double { floor(min(v * min(1.2, density), 0.999) * steps) }
            for y in Int(area.minY)..<Int(area.maxY) {
                for x in Int(area.minX)..<Int(area.maxX) {
                    if step(f(Double(x), Double(y))) / steps * 0.9 > bayer[y % 8][x % 8] { canvas.set(x, y) }
                }
            }
        case .chunky:
            var y = Int(area.minY)
            while y < Int(area.maxY) {
                var x = Int(area.minX)
                while x < Int(area.maxX) {
                    let v = f(Double(x) + 1, Double(y) + 1) * min(1.2, density)
                    if v > bayer4[(y / 2) % 4][(x / 2) % 4] { canvas.fillRect(CGRect(x: x, y: y, width: 2, height: 2)) }
                    x += 2
                }
                y += 2
            }
        case .voronoi:
            let points = layout.points
            guard !points.isEmpty else { break }
            func nearest(_ x: Int, _ y: Int) -> Int {
                var best = 0, distance = Double.infinity
                for (index, p) in points.enumerated() {
                    let d = (Double(x) - p.x) * (Double(x) - p.x) + (Double(y) - p.y) * (Double(y) - p.y)
                    if d < distance { distance = d; best = index }
                }
                return best
            }
            let minX = Int(area.minX), maxX = Int(area.maxX) - 1, minY = Int(area.minY), maxY = Int(area.maxY) - 1
            for y in minY...maxY {
                for x in minX...maxX {
                    let cell = nearest(x, y)
                    let edge = x == minX || y == minY || x == maxX || y == maxY
                        || cell != nearest(x + 1, y) || cell != nearest(x, y + 1)
                    let tone = points[cell].weight / 3 * 0.45 * min(1.3, density)
                    if edge || tone > bayer[y % 8][x % 8] { canvas.set(x, y) }
                }
            }
            for p in points { canvas.fillCircle(p.x, p.y, 1.5, black: false); canvas.fillCircle(p.x, p.y, 1) }
        case .rings:
            for p in layout.points {
                // Heavier points ring out further, like louder sounds.
                let count = Int(((p.weight * 2 + 1) * min(1.3, density)).rounded())
                for ring in 0..<count { canvas.strokeCircle(p.x, p.y, 4 + Double(ring) * 4) }
                canvas.fillCircle(p.x, p.y, 2)
            }
        case .waveform:
            let mid = area.midY + 8, bar = density > 1.2 ? 2.0 : 3.0
            // Loud at heavy key points, quiet between topics, like speech.
            func loudness(_ x: Double) -> Double {
                layout.points.map { p in p.weight / 3 * exp(-(x - p.x) * (x - p.x) / (2 * 36)) }.max() ?? 0
            }
            var x = area.minX + 1
            while x < area.maxX - 1 {
                let amplitude = 2 + loudness(x) * 64 * random.range(0.35, 1)
                canvas.fillRect(CGRect(x: x, y: (mid - amplitude / 2).rounded(), width: bar - 1, height: amplitude.rounded()))
                x += bar
            }
        case .sunburst:
            let core = layout.core
            for p in layout.points {
                let angle = atan2(p.y - core.y, p.x - core.x), reach = hypot(p.x - core.x, p.y - core.y)
                let rays = Int(p.weight * 3 * min(1.5, density))
                for ray in 0..<rays {
                    let spread = (Double(ray) / Double(max(rays - 1, 1)) - 0.5) * 0.5
                    let length = reach * random.range(0.65, 1.1)
                    canvas.line(core.x + cos(angle + spread) * 11, core.y + sin(angle + spread) * 11,
                                core.x + cos(angle + spread) * length, core.y + sin(angle + spread) * length)
                }
                canvas.fillCircle(p.x, p.y, 1 + p.weight * 0.6)
            }
            canvas.strokeCircle(core.x, core.y, 8)
        case .dots:
            for p in layout.points {
                let count = Int(Double(10 + 12 * Int(p.weight)) * density)
                for _ in 0..<count {
                    let x = p.x + random.gaussian() * p.spread, y = p.y + random.gaussian() * p.spread
                    guard inside(Int(x), Int(y)) else { continue }
                    canvas.fillCircle(x, y, random.next() < 0.25 ? 1.6 : 0.8)
                }
                canvas.fillCircle(p.x, p.y, 1.5 + p.weight * 0.6)
            }
        case .lines:
            // A star chart: faint specks, links that stop short of each star.
            for _ in 0..<Int(36 * density) {
                canvas.set(Int(random.range(area.minX, area.maxX)), Int(random.range(area.minY, area.maxY)))
            }
            func link(_ a: (Double, Double, Double), _ b: (Double, Double, Double)) {
                let dx = b.0 - a.0, dy = b.1 - a.1, length = hypot(dx, dy)
                guard length > a.2 + b.2 + 6 else { return }
                let ux = dx / length, uy = dy / length
                canvas.line(a.0 + ux * (a.2 + 3), a.1 + uy * (a.2 + 3), b.0 - ux * (b.2 + 3), b.1 - uy * (b.2 + 3))
            }
            let coreStar = (layout.core.x, layout.core.y, 6.0)
            for (index, topic) in layout.topics.enumerated() {
                let star = (topic.x, topic.y, 3.0)
                link(coreStar, star)
                for p in layout.points where p.topic == index {
                    let radius = (1 + p.weight * 0.5) * (0.75 + 0.3 * min(density, 1.7))
                    if hypot(p.x - topic.x, p.y - topic.y) > 4 { link(star, (p.x, p.y, radius)) }
                    canvas.fillCircle(p.x, p.y, radius)
                }
                canvas.fillCircle(topic.x, topic.y, 3)
            }
            canvas.fillCircle(layout.core.x, layout.core.y, 6)
            canvas.fillCircle(layout.core.x, layout.core.y, 4.5, black: false)
            canvas.fillCircle(layout.core.x, layout.core.y, 2.5)
        case .contours:
            let levels = stride(from: 0.12, through: 0.95, by: density > 1.2 ? 0.1 : density < 0.8 ? 0.22 : 0.15)
                .map { $0 }
            func band(_ v: Double) -> Int { levels.lastIndex { v >= $0 }.map { $0 + 1 } ?? 0 }
            for y in Int(area.minY)..<Int(area.maxY) {
                for x in Int(area.minX)..<Int(area.maxX) {
                    let here = band(f(Double(x), Double(y)))
                    if here != band(f(Double(x + 1), Double(y))) || here != band(f(Double(x), Double(y + 1))) {
                        canvas.set(x, y)
                    }
                }
            }
            for p in layout.points where p.weight >= 3 { canvas.fillCircle(p.x, p.y, 1.5) }
        case .halftone:
            let step = density > 1.2 ? 5.0 : density < 0.8 ? 8.0 : 6.0
            var y = area.minY + step / 2
            var row = 0
            while y < area.maxY {
                var x = area.minX + step / 2 + (row % 2 == 0 ? 0 : step / 2)
                while x < area.maxX {
                    let radius = f(x, y) * step * 0.62
                    if radius >= 0.5 { canvas.fillCircle(x, y, radius) }
                    x += step
                }
                y += step * 0.866
                row += 1
            }
        case .hatching:
            let spacing = density > 1.2 ? 3 : density < 0.8 ? 6 : 4
            for y in Int(area.minY)..<Int(area.maxY) {
                for x in Int(area.minX)..<Int(area.maxX) {
                    let value = f(Double(x), Double(y))
                    guard value > 0.16 else { continue }
                    // The nearest key point's topic picks the hatch direction.
                    let nearest = layout.points.min {
                        hypot($0.x - Double(x), $0.y - Double(y)) < hypot($1.x - Double(x), $1.y - Double(y))
                    }?.topic ?? 0
                    let on: Bool
                    switch nearest % 4 {
                    case 0: on = (x + y) % spacing == 0
                    case 1: on = ((x - y) % spacing + spacing) % spacing == 0
                    case 2: on = y % spacing == 0
                    default: on = x % spacing == 0
                    }
                    let edge = (f(Double(x + 1), Double(y)) > 0.16) != (value > 0.16)
                        || (f(Double(x), Double(y + 1)) > 0.16) != (value > 0.16)
                    if on || edge || value > 0.85 { canvas.set(x, y) }
                }
            }
        case .flow:
            let step = density > 1.2 ? 7.0 : density < 0.8 ? 12.0 : 9.0
            var y = area.minY + step / 2
            while y < area.maxY {
                var x = area.minX + step / 2
                while x < area.maxX {
                    var px = x + random.range(-step / 3, step / 3), py = y + random.range(-step / 3, step / 3)
                    let strength = f(px, py)
                    let length = Int(4 + strength * 18)
                    if strength > 0.04 {
                        for _ in 0..<length {
                            let gx = f(px + 1, py) - f(px - 1, py), gy = f(px, py + 1) - f(px, py - 1)
                            let norm = hypot(gx, gy)
                            guard norm > 1e-4 else { break }
                            // Perpendicular to the gradient: strokes circle the clusters.
                            let nx = px - gy / norm * 1.2, ny = py + gx / norm * 1.2
                            guard area.contains(CGPoint(x: nx, y: ny)) else { break }
                            canvas.line(px, py, nx, ny, width: strength > 0.6 ? 2 : 1)
                            px = nx; py = ny
                        }
                    }
                    x += step
                }
                y += step
            }
        }
    }

    // MARK: Terms

    /// Whether one names the other, e.g. "Next" and "Next steps".
    static func repeats(_ a: String, _ b: String) -> Bool {
        func key(_ text: String) -> String { text.lowercased().filter(\.isLetter) }
        let x = key(a), y = key(b)
        return !x.isEmpty && !y.isEmpty && (x.contains(y) || y.contains(x))
    }

    /// The title in one line, or two balanced ones, at the largest size that fits.
    /// One line wins until it would drop below 16 px.
    private static func titleLines(_ title: String, width: Double, start: Double, ramp: [Double],
                                   font: (Double) -> CTFont) -> (lines: [String], size: Double) {
        func widest(_ lines: [String], _ size: Double) -> Double {
            lines.map { Double(LabCanvas.measure($0, font: font(size)).width) }.max() ?? 0
        }
        let words = title.split(whereSeparator: \.isWhitespace).map(String.init)
        let split = words.count < 2 ? nil : (1..<words.count)
            .map { [words[..<$0].joined(separator: " "), words[$0...].joined(separator: " ")] }
            .min { widest($0, start) < widest($1, start) }
        let foot = ramp.first ?? 11
        for size in ramp.reversed() where size <= start {
            if widest([title], size) <= width && (size >= min(start, 16) || split == nil) { return ([title], size) }
            if let split, widest(split, size) <= width { return (split, size) }
        }
        var line = title
        while widest([line + "…"], foot) > width && line.count > 1 { line.removeLast() }
        return ([line == title ? line : line + "…"], foot)
    }

    private static func drawTerms(_ canvas: inout LabCanvas, semantics: VisualSemantics, title: String,
                                  layout: Layout, rubric: VisualRubric) {
        // "No terms" means no words at all, including an integrated title.
        let integrated = rubric.title == .integrated && !title.isEmpty && rubric.text != .none
        guard rubric.text != .none || integrated else { return }
        let fits = { (term: String) in term.count <= rubric.maxTermCharacters }
        func font(_ size: Double) -> CTFont {
            CTFontCreateWithName(rubric.typeface.fontName as CFString, size, nil)
        }
        func place(_ lines: [String], size: Double, at point: (x: Double, y: Double), emphasis: Bool) {
            let style = emphasis ? rubric.termStyle : .plain
            let black = style != .inverse
            // Dense screens leave slabs beside a thin halo: clear a wider margin there.
            let dense: Set<VisualRubric.Marks> = [.halftone, .dither, .terraces, .chunky, .hatching, .survey]
            let backing = style == .plain ? (dense.contains(rubric.marks) ? 3 : 2) : 3
            let pitch = Double(CTFontGetCapHeight(font(size))) + 6 + Double(backing)
            // Keep the block inside the frame: shift it rather than let it run off an edge.
            let half = (lines.map { Double(LabCanvas.measure($0, font: font(size)).width) }.max() ?? 0) / 2 + Double(backing) + 1
            let rise = Double(CTFontGetAscent(font(size))) + Double(backing)
            let span = pitch * Double(lines.count - 1) / 2
            let x = min(max(point.x, 2 + half), 198 - half)
            let y = min(max(point.y, 2 + rise + span), layout.area.maxY - 2 - span)
            let point = (x: x, y: y)
            // Try the spot itself, then nudge around it; force the last try for the main words.
            let offsets: [(Double, Double)] = [(0, 0), (0, -12), (0, 12), (-14, 0), (14, 0), (0, -22), (0, 22)]
            for (attempt, (dx, dy)) in offsets.enumerated() {
                let force = emphasis && attempt == offsets.count - 1
                let top = point.y + dy - pitch * Double(lines.count - 1) / 2
                let centers = lines.indices.map { (point.x + dx, top + pitch * Double($0)) }
                guard force || zip(lines, centers).allSatisfy({ canvas.canPlace($0, font: font(size), cx: $1.0, cy: $1.1, backing: backing) })
                else { continue }
                for (line, center) in zip(lines, centers) {
                    guard let frame = canvas.text(line, font: font(size), cx: center.0, cy: center.1,
                                                  black: black, backing: backing, force: true) else { continue }
                    if style == .boxed {
                        let box = frame.insetBy(dx: -1, dy: -1).integral
                        canvas.fillRect(CGRect(x: box.minX, y: box.minY, width: box.width, height: 1))
                        canvas.fillRect(CGRect(x: box.minX, y: box.maxY - 1, width: box.width, height: 1))
                        canvas.fillRect(CGRect(x: box.minX, y: box.minY, width: 1, height: box.height))
                        canvas.fillRect(CGRect(x: box.maxX - 1, y: box.minY, width: 1, height: box.height))
                    }
                }
                return
            }
        }
        func place(_ term: String, size: Double, at point: (x: Double, y: Double), emphasis: Bool) {
            place([term], size: size, at: point, emphasis: emphasis)
        }
        /// Star charts: try spots all around a star and take the one that erases the
        /// least of the links and stars; prefer the side away from the core on ties.
        /// Minor labels with no clear spot are left out.
        @discardableResult
        func placeAround(_ lines: [String], size: Double, star: (x: Double, y: Double, radius: Double), emphasis: Bool) -> Bool {
            let backing = 2.0
            let pitch = Double(CTFontGetCapHeight(font(size))) + 6 + backing
            let width = (lines.map { Double(LabCanvas.measure($0, font: font(size)).width) }.max() ?? 0) + 2 * backing
            let capBlock = Double(CTFontGetCapHeight(font(size))) + pitch * Double(lines.count - 1)
            let height = Double(CTFontGetAscent(font(size)) + CTFontGetDescent(font(size))) + pitch * Double(lines.count - 1) + 2 * backing
            var best: (center: (x: Double, y: Double), cost: Double)?
            for step in 0..<16 {
                let angle = Double(step) / 16 * 2 * .pi
                let ux = cos(angle), uy = sin(angle)
                for gap in [3.0, 7.0] {
                    let cx = star.x + ux * (width / 2 + star.radius + gap)
                    let cy = star.y + uy * (capBlock / 2 + backing + star.radius + gap)
                    let rect = CGRect(x: cx - width / 2, y: cy - height / 2, width: width, height: height)
                    guard canvas.isFree(rect), layout.area.insetBy(dx: -4, dy: -4).contains(rect) else { continue }
                    let away = hypot(star.x - layout.core.x, star.y - layout.core.y) < 1 ? 0
                        : (ux * (star.x - layout.core.x) + uy * (star.y - layout.core.y)) / hypot(star.x - layout.core.x, star.y - layout.core.y)
                    let cost = Double(canvas.ink(in: rect)) * 4 - away * 3 + gap * 0.5
                    if best == nil || cost < best!.cost { best = ((cx, cy), cost) }
                }
            }
            if let best {
                place(lines, size: size, at: best.center, emphasis: emphasis)
                return true
            } else if emphasis {
                place(lines, size: size, at: (star.x, star.y + star.radius + size * 0.5 + 6), emphasis: true)
                return true
            }
            return false
        }

        let extras = max(0, rubric.extraTerms)
        let face = rubric.typeface
        let coreSize = face.size(extras == 0 ? .hero : extras <= 4 ? .display : .label)
        let showsTitle = rubric.title != .none && !title.isEmpty
        if integrated && rubric.marks == .overworld {
            // The castle's map sign: a white box with a 1 px frame, under the castle.
            // Only one short word gets the large size; anything else stays at label size.
            canvas.reserve(CGRect(x: snap(layout.core.x) - 2, y: snap(layout.core.y) - 2, width: 20, height: 20))
            let short = !title.contains(" ") && title.count <= 7
            let fitted = titleLines(title, width: 150, start: short ? face.size(.hero) : face.size(.label),
                                    ramp: face.ramp.filter { $0 >= face.size(.label) }, font: font)
            let lineHeight = Double(CTFontGetCapHeight(font(fitted.size))) + 7
            let width = (fitted.lines.map { Double(LabCanvas.measure($0, font: font(fitted.size)).width) }.max() ?? 0) + 8
            let height = lineHeight * Double(fitted.lines.count) + 5
            let cx = snap(layout.core.x) + 8
            var top = snap(layout.core.y) + 20
            if top + height > 196 { top = snap(layout.core.y) - 4 - height }
            let box = CGRect(x: min(max(cx - width / 2, 2), 198 - width), y: max(2, top), width: width, height: height).integral
            canvas.fillRect(box)
            canvas.fillRect(box.insetBy(dx: 1, dy: 1), black: false)
            for (index, line) in fitted.lines.enumerated() {
                canvas.text(line, font: font(fitted.size), cx: box.midX,
                            cy: box.minY + 2.5 + lineHeight * (Double(index) + 0.5), force: true)
            }
            canvas.reserve(box)
        } else if integrated {
            // The title takes the core term's place, so the picture names the note once.
            let fitted = titleLines(title, width: layout.area.width - 8, start: coreSize,
                                    ramp: face.ramp.filter { $0 >= face.size(.label) },
                                    font: font)
            if rubric.marks == .lines {
                placeAround(fitted.lines, size: fitted.size, star: (layout.core.x, layout.core.y, 6), emphasis: true)
            } else {
                place(fitted.lines, size: fitted.size, at: (layout.core.x, layout.core.y), emphasis: true)
            }
        } else if rubric.text != .none && !(showsTitle && repeats(title, semantics.core)) {
            var core = semantics.core
            var size = coreSize
            while LabCanvas.measure(core, font: font(size)).width > layout.area.width - 8,
                  let next = face.smaller(than: size), next >= face.size(.label) { size = next }
            if LabCanvas.measure(core, font: font(size)).width > layout.area.width - 8 { core = String(core.prefix(10)) }
            if rubric.marks == .lines {
                placeAround([core], size: size, star: (layout.core.x, layout.core.y, 6), emphasis: true)
            } else {
                place(core, size: size, at: (layout.core.x, layout.core.y), emphasis: true)
            }
        }
        guard extras > 0 else { return }
        let small = face.size(.label)
        /// Survey sizes topics by weight; elsewhere they share the label size.
        func topicSize(_ mass: Double) -> Double {
            guard rubric.marks == .survey else { return small }
            return face.size(mass >= 7 ? .display : mass >= 4 ? .label : .caption)
        }
        /// Beside a star, on the side away from the core, so links stay clear.
        func beside(_ term: String, size: Double, x: Double, y: Double, radius: Double) -> (x: Double, y: Double) {
            if rubric.marks == .overworld { return (snap(x) + 4, snap(y) + (radius >= 3 ? 24 : 15)) }
            guard rubric.marks == .lines || rubric.marks == .survey else { return (x, y) }
            let half = Double(LabCanvas.measure(term, font: font(size)).width) / 2
            let side: Double = x >= layout.core.x ? 1 : -1
            let shifted = x + side * (half + radius + 4)
            // Flip sides near the frame's edge.
            if shifted - half < layout.area.minX || shifted + half > layout.area.maxX {
                return (x - side * (half + radius + 4), y)
            }
            return (shifted, y)
        }

        var shown = 0
        let topics = layout.topics.enumerated().sorted { $0.element.weight > $1.element.weight }
        for (index, topic) in topics where shown < extras
        && fits(topic.term) && !(showsTitle && repeats(title, topic.term)) && !repeats(semantics.core, topic.term) {
            if rubric.marks == .lines {
                if placeAround([topic.term], size: topicSize(topic.weight), star: (topic.x, topic.y, 3), emphasis: false) { shown += 1 }
                continue
            }
            let anchor: (x: Double, y: Double)
            if rubric.marks == .survey || rubric.marks == .overworld {
                anchor = beside(topic.term, size: topicSize(topic.weight), x: topic.x, y: topic.y, radius: 3)
            } else if hypot(topic.x - layout.core.x, topic.y - layout.core.y) < 12 {
                // In free clusters the core sits on the heaviest topic: label that one beside it.
                let point = layout.points.first { $0.topic == index }
                anchor = (point?.x ?? topic.x, (point?.y ?? topic.y) + 14)
            } else {
                anchor = (topic.x, topic.y)
            }
            place(topic.term, size: topicSize(topic.weight), at: anchor, emphasis: false)
            shown += 1
        }
        for point in layout.points.sorted(by: { $0.weight > $1.weight }) where shown < extras && fits(point.term) {
            if point.term == layout.topics[point.topic].term || (showsTitle && repeats(title, point.term))
                || repeats(semantics.core, point.term) { continue }
            let size = face.size(point.weight >= 3 ? .label : .caption)
            if rubric.arrangement == .timeline {
                place(point.term, size: size, at: (point.x, point.y - 32), emphasis: false)
                shown += 1
                continue
            }
            if rubric.marks == .lines {
                let radius = (1 + point.weight * 0.5) * (0.75 + 0.3 * min(rubric.density.factor, 1.7))
                if placeAround([point.term], size: size, star: (point.x, point.y, radius), emphasis: false) { shown += 1 }
                continue
            }
            let radius = rubric.marks == .overworld ? (point.weight >= 3 ? 3 : 1)
                : rubric.marks == .survey ? 3 + point.weight : 1 + point.weight * 0.5
            place(point.term, size: size, at: beside(point.term, size: size, x: point.x, y: point.y, radius: radius),
                  emphasis: false)
            shown += 1
        }
    }
}
