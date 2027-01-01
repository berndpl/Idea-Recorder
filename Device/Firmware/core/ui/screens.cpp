#include "core/ui/screens.h"

#include <algorithm>
#include <cmath>

#include "core/ui/format.h"
#include "core/ui/metrics.h"

namespace ui {

using gfx::Canvas;
using gfx::Corner;
using gfx::Fill;
using gfx::Ink;
using gfx::Rect;
using model::Note;
using model::Settings;

// ---- Layout questions ------------------------------------------------------

namespace {
constexpr int kRecordTop = 26;  // Height of the Record cell below a header.
constexpr int kRecordGap = 5;
int listRowMinimum(const Metrics& m) { return 2 * m.cap + (m.large ? 14 : 15); }
int recordHeight(const Metrics& m, bool hero) {
  if (m.top) return kRecordTop - (14 - m.cap) / 2;
  const int base = m.cap + 7;
  if (hero) return base;
  // Use available room to make Record taller without displacing a note.
  const int room = m.y1 - m.y0 - base - kRecordGap, least = listRowMinimum(m);
  const int rows = std::min(room / least, m.large ? 3 : 4);
  return base + std::min(14, room - rows * least);
}
int belowRecord(const Metrics& m, bool hero) { return m.y0 + recordHeight(m, hero) + kRecordGap; }
int rowsIn(int height, int least) { return height / least; }
}  // namespace

HomePlan homePlan(const Settings& s) {
  const Metrics m = metrics(s);
  const bool hero = s.home == model::Home::Hero;
  const int least = listRowMinimum(m);
  const int laterLimit = m.top && m.large ? 3 : 4;
  const int later = std::min(rowsIn(m.y1 - m.y0, least), laterLimit);
  if (hero) return {0, later, true};
  // Two lines per note. Hidden space is given to the rows, so a full page fills the height (spec 3.6).
  const int firstLimit = m.top || m.large ? 3 : 4;
  return {std::min(rowsIn(m.y1 - belowRecord(m, false), least), firstLimit), later, false};
}
int homePage(const HomePlan& p, int position) { return position < p.first ? 0 : 1 + (position - p.first) / p.later; }
int homePages(const HomePlan& p, uint32_t total) {
  return !total ? 1 : 1 + homePage(p, int(total));
}
int homeStart(const HomePlan& p, int page) { return page == 0 ? 0 : p.first + (page - 1) * p.later; }

int visibleRows(const Settings& s, bool heading, bool footer) {
  const Metrics m = metrics(s);
  const int from = m.y0 + (heading && !m.top ? m.pitch() : 0);
  return (m.y1 + (m.top ? 1 : 0) - from) / m.pitch() - int(footer);
}

static int firstLine(const Metrics& m, bool heading) {
  if (m.top) return m.y0 + m.reading();
  return heading ? m.y0 + 4 + m.cap + m.cap + 8 : m.first() + m.reading();
}
TextPlan textPlan(const Settings& s, bool heading) {
  const Metrics m = metrics(s);
  const int last = m.top ? 189 : m.last();
  return {m.readEnd - m.read, 1 + (last - firstLine(m, heading)) / m.reading(), m.body};
}
gfx::Turn turn(const Settings& s) { return gfx::Turn(int(s.orientation)); }

// ---- Drawing ---------------------------------------------------------------

namespace {

void recordCell(Canvas& c, const Context& ctx, const Metrics& m, const Home& h, bool hero) {
  const Rect r{m.x0, m.y0, m.x1 - m.x0, recordHeight(m, hero)};
  const int baseline = r.y + (r.h + m.cap) / 2;
  if (!h.bar.empty()) {
    c.box(r, Fill::Black, Corner::Medium);
    c.text(m.text, baseline, text::fit(h.bar, *m.body, m.textEnd - m.text), *m.body, Ink::White);
    return;
  }
  const bool on = h.focus == -1;
  const std::string word(tr(S::Record, ctx.settings.language));
  c.box(r, on ? Fill::Black : Fill::Plate, Corner::Medium);
  if (!on) c.halo(m.text, baseline, word, *m.body, 1);
  c.text(m.text, baseline, word, *m.body, solid(on));
}

std::string ageOf(const Context& ctx, const Note& n) { return age(n.created, ctx.utc, n.number, ctx.settings.language); }
// The drawing beside an age that begins at `end`.
bool hasText(const Note& n) { return n.text == model::TextState::Done; }

void busyLine(Canvas& c, const Context& ctx, const Metrics& m, const Home& h, int baseline, int end, bool on) {
  c.text(m.text, baseline, text::fit(tr(h.busy, ctx.settings.language), *m.body, end - m.text), *m.body, solid(on));
}

// A translated note carries the language it was spoken in, as a small framed sign that ends at `end`. Returns where the space
// left of it ends; without a sign that is `end`.
int languageBadge(Canvas& c, const Metrics& m, std::string_view language, int end, int baseline, bool on) {
  if (language.empty()) return end;
  const std::string sign = languageSign(language);
  const font::Face& f = font::label;
  const int w = text::width(sign, f) + 8, h = f.cap + 6;
  const Rect r{end - w, baseline - (m.cap + h) / 2, w, h};
  c.box(r, on ? Fill::White : Fill::Black, Corner::Small);
  c.text(r.x + 4, r.y + 3 + f.cap, sign, f, solid(!on));
  return r.x - 8;
}
std::string_view spokenIn(const Note& n) { return n.translated() ? std::string_view(n.language) : std::string_view(); }

// "No speech" and a failed transcription are told apart from a note that only waits (REQ-UI-1).
std::string ending(const Context& ctx, const Note& n) {
  if (n.text == model::TextState::NoSpeech) return std::string(tr(S::NoSpeech, ctx.settings.language));
  if (n.text == model::TextState::Failed) return std::string(tr(S::TranscriptionFailed, ctx.settings.language));
  return {};
}

constexpr int kLargeProgressSize = 9, kLargeProgressHeight = 11, kProgressGap = 5;
void progressMark(Canvas& c, int x, int y, bool on, bool summarizing, bool large = false) {
  static const char* const ear[] = {".###.", "#...#", "#.#.#", "..#.#", "...#.", "..#..", "..##."};
  static const char* const list[] = {".....", "#.###", ".....", "#.###", ".....", "#.###", "....."};
  static const char* const largeEar[] = {"..#####..", ".##...##.", "##.....#.", "#..###.#.", "#..#...#.",
                                         "##.#...#.", ".#..#.##.", ".#....#..", ".#...##..", ".##.##...", "..###...."};
  static const char* const largeList[] = {".........", "##.######", "##.######", ".........", "##.######",
                                          "##.######", ".........", "##.######", "##.######", ".........", "........."};
  if (large) c.art(x, y, summarizing ? largeList : largeEar, kLargeProgressHeight, on);
  else c.art(x, y, summarizing ? list : ear, 7, on);
}

// The large note has a single line for the age.
void progressBesideAge(Canvas& c, const Metrics& m, int ageLeft, int baseline, bool on, bool summarizing) {
  progressMark(c, ageLeft - 6, baseline - m.cap / 2 - 3, on, summarizing);
}

// A list row whose drawing takes the place of its text, with the age at the right.
void drawingRow(Canvas& c, const Context& ctx, const Metrics& m, const Home& h, const Note& n, Rect r, bool on) {
  if (on) c.box(r, Fill::Black, Corner::Medium);
  const int baseline = r.y + m.inRow(r.h);
  const std::string old = ageOf(ctx, n);
  const bool processing = h.processingNote && h.processingNote == n.number;
  const int end = m.textEnd - text::width(old, *m.body);
  if (processing) {
    const int ageBase = r.y + (r.h - m.cap - kProgressGap - kLargeProgressHeight) / 2 + m.cap;
    const int progressX = (end + m.textEnd - kLargeProgressSize) / 2;
    right(c, m.textEnd, ageBase, old, *m.body, light(on));
    progressMark(c, progressX, ageBase + kProgressGap, on, h.summarizing, true);
  } else {
    right(c, m.textEnd, baseline, old, *m.body, light(on));
    if (h.busyNote == n.number) return busyLine(c, ctx, m, h, baseline, end - 6, on);
  }
  sketch(c, {m.text, r.y + 5, std::max(0, end - m.text - 6), r.h - 10}, n.wave, n.number, on);
}

// Sleep and Home put the same picture in the same pixels.
void heroPicture(Canvas& c, const Context& ctx, const Metrics& m, const std::optional<TopicPicture>& topic, bool hideText) {
  const Rect area = inside({m.text, m.y0, m.textEnd - m.text, m.y1 - 7 - m.cap - 10 - m.y0});
  const auto words = hideText ? model::TopicText::Off : ctx.settings.topicText;
  heroTopicPicture(c, area, topic ? &topic->insights : nullptr, topic ? topic->seed : 0, ctx.settings.style, words,
                   belowRecord(m, true) + 1);
}

// Home adds the age and recording status below the picture.
void hero(Canvas& c, const Context& ctx, const Metrics& m, const Home& h, const Note& n) {
  constexpr bool on = false;
  const int base = m.y1 - 7;
  const std::string old = ageOf(ctx, n), word = ending(ctx, n);
  const bool processing = h.processingNote && h.processingNote == n.number;
  const bool busy = !processing && h.busyNote == n.number;
  const int needed = busy ? text::width(tr(h.busy, ctx.settings.language), *m.body) : processing ? 0 : text::width(word, *m.body);
  const int ageLeft = m.textEnd - text::width(old, *m.body);
  int end = ageLeft - 10;
  if (end - m.text >= needed) right(c, m.textEnd, base, old, *m.body, light(on));
  else end = m.textEnd;
  if (processing) progressBesideAge(c, m, ageLeft, base, on, h.summarizing);
  if (busy) busyLine(c, ctx, m, h, base, end, on);
  else if (!processing && !word.empty()) c.text(m.text, base, text::fit(word, *m.body, end - m.text), *m.body, light(on));
  else if (!h.visual || h.hideTopicText || ctx.settings.topicText == model::TopicText::Off) {
    if (!processing && !h.hideTopicText && hasText(n)) {
      end = languageBadge(c, m, spokenIn(n), end, base, on);
      auto caption = n.title.empty() ? n.preview : n.title;
      std::replace(caption.begin(), caption.end(), '\n', ' ');
      c.text(m.text, base, text::fit(caption, *m.body, end - m.text), *m.body, solid(on));
    } else c.text(m.text, base, duration(n.seconds()), *m.body, solid(on));
  }
  heroPicture(c, ctx, m, h.visual, h.hideTopicText);
}

// The largest type in which a title fits into this space without a split word; at last the reading size, which may be cut.
const font::Face& largest(std::string_view title, const Metrics& m, int width, int height) {
  for (const font::Face* f : {&font::numeral, &font::title_l, &font::title_m}) {
    const auto lines = text::wrap(title, *f, width);
    if (f->cap + (f->cap + 9) * (int(lines.size()) - 1) <= height && !text::splitsWord(title, lines)) return *f;
  }
  return *m.body;
}

// One note on two lines (the default Home); a recording without text needs only one, in the middle of the same space.
void doubleLine(Canvas& c, const Context& ctx, const Metrics& m, const Home& h, const Note& n, Rect r, bool on,
                bool alignTop) {
  if ((h.processingNote && h.processingNote == n.number) || !hasText(n)) return drawingRow(c, ctx, m, h, n, r, on);
  const int step = m.cap + 7;
  const int a = alignTop ? r.y + (21 + m.cap) / 2 : r.bottom() - 6 - step, b = a + step;
  if (on) {
    const int top = alignTop ? r.y : std::max(r.y, a - m.cap - 4);
    c.box({r.x, top, r.w, b + 7 - top}, Fill::Black, Corner::Medium);
  }
  const int width = m.textEnd - m.text;
  const bool busy = h.busyNote == n.number;
  const std::string age = ageOf(ctx, n);
  right(c, m.textEnd, a, age, *m.body, light(on));
  const int beforeAge = m.textEnd - text::width(age, *m.body) - 6;
  const int end = busy ? beforeAge : languageBadge(c, m, spokenIn(n), beforeAge, a, on);
  const int gap = 6;
  const auto& categoryFace = font::label;
  const std::string category = busy ? std::string{} : text::fit(n.category, categoryFace,
      end - m.text - gap - text::width("A...", *m.body));
  const int titleEnd = category.empty() ? end : end - gap - text::width(category, categoryFace);
  std::string first = n.title, second = n.preview;
  if (first.empty()) {
    const auto lines = text::wrap(n.preview, *m.body, titleEnd - m.text, 0, 3);
    if (!lines.empty()) first = n.preview.substr(lines[0].start, lines[0].length);
    second = lines.size() > 1 ? n.preview.substr(lines[1].start) : "";
  }
  if (busy) busyLine(c, ctx, m, h, a, end, on);
  else {
    const int x = c.text(m.text, a, text::fit(first, *m.body, titleEnd - m.text), *m.body, solid(on));
    if (!category.empty()) c.text(x + gap, a, category, categoryFace, light(on));
  }
  for (char& ch : second) if (ch == '\n') ch = ' ';
  c.text(m.text, b, text::fit(second, *m.body, width), *m.body, solid(on));
}

// Show the Settings shortcut wherever its row is visible.
// It is not a recording: it stands at the bottom of the page, below a dotted line. `y` is where the recordings end.
// Alone on a page it stands at the top, where the eye starts, with nothing to be set apart from.
constexpr int kApart = 6;                            // the line and the air around it
int settingsHeight(const Metrics& m, int y) { return std::min(2 * m.cap + 15, m.y1 - y - kApart); }
void settingsRow(Canvas& c, const Context& ctx, const Metrics& m, const Home& h, int y, bool on) {
  const bool alone = h.page && h.notes.empty();
  const int height = settingsHeight(m, y);
  const Rect r{m.x0, alone ? y : m.y1 - height, m.x1 - m.x0, height};
  if (!alone) c.hline(m.text, m.textEnd, r.y - 4, 2);
  if (on) c.box(r, Fill::Black, Corner::Medium);
  const int step = m.cap + 7, a = r.y + (r.h - step + m.cap) / 2, width = m.textEnd - m.text;
  c.text(m.text, a, text::fit(tr(S::Settings, ctx.settings.language), *m.body, width), *m.body, solid(on));
  const std::string_view hint = tr(S::HoldSwitch, ctx.settings.language);
  switchText(c, m.text, a + step, hint, hintFace(hint, *m.body, width), light(on));
}

// Before the first recording: a dot whose rings dissolve outwards, in the middle of the free space. No words: Record is focused above.
void nothingYet(Canvas& c, const Metrics& m, int top, int bottom) {
  const int x = (m.x0 + m.x1) / 2, y = (top + bottom) / 2;
  const float outer = float(std::min({44, (bottom - top) / 2 - 4, (m.x1 - m.x0) / 2 - 4}));
  if (outer < 16) return;
  const auto disc = [&](float cx, float cy, float r) {
    for (int py = int(cy - r) - 1; py <= int(cy + r) + 1; py++)
      for (int px = int(cx - r) - 1; px <= int(cx + r) + 1; px++)
        if ((float(px) - cx) * (float(px) - cx) + (float(py) - cy) * (float(py) - cy) <= r * r) c.set(px, py, true);
  };
  disc(float(x), float(y), outer * 0.2f);
  // Each ring has the same number of dots, in line with the others, so the space between them grows; the dots shrink.
  constexpr int kDots = 24;
  static constexpr struct { float at, dot; } kRings[] = {{0.42f, 2.3f}, {0.62f, 1.9f}, {0.81f, 1.5f}, {1.0f, 1.0f}};
  for (const auto& ring : kRings)
    for (int i = 0; i < kDots; i++) {
      const float turn = 6.2831853f * float(i) / kDots;
      disc(std::round(float(x) + outer * ring.at * std::cos(turn)), std::round(float(y) + outer * ring.at * std::sin(turn)), ring.dot);
    }
}

void body(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome, const Home& h) {
  const HomePlan plan = homePlan(ctx.settings);
  if (plan.hero && h.page == 0 && (h.recording || !h.notes.empty())) {
    if (h.recording) {
      heroPicture(c, ctx, m, h.visual, true);
    } else {
      hero(c, ctx, m, h, h.notes.front());
    }
    if (!h.bar.empty()) {
      c.fill({m.x0, m.y0, m.x1 - m.x0, recordHeight(m, true)}, Fill::White);
      recordCell(c, ctx, m, h, true);
    }
    return;
  }
  int y = m.y0;
  if (plan.hero && !h.total) {
    heroPicture(c, ctx, m, {}, true);
    c.fill({m.x0, m.y0, m.x1 - m.x0, recordHeight(m, true)}, Fill::White);
    const int bottom = m.y1 - settingsHeight(m, m.y0) - kApart;
    c.fill({m.x0, bottom, m.x1 - m.x0, m.y1 - bottom}, Fill::White);
  }
  if (h.page == 0) recordCell(c, ctx, m, h, plan.hero), y = belowRecord(m, plan.hero);
  if (!plan.hero && !h.total) {
    nothingYet(c, m, y, m.y1 - settingsHeight(m, y) - kApart);
  }
  const int full = h.page ? plan.later : plan.first;
  const int rest = m.y1 - y;
  int bottom = y;
  if (full > 0) {
    for (int k = 0; k < int(h.notes.size()) && k < full; k++) {
      const int at = y + (rest * k + full / 2) / full;
      bottom = y + (rest * (k + 1) + full / 2) / full;
      const bool alignTop = !m.top && h.page > 0 && k == 0;
      doubleLine(c, ctx, m, h, h.notes[size_t(k)], {m.x0, at, m.x1 - m.x0, bottom - at - 1}, h.focus == k, alignTop);
    }
  }
  if (h.page + 1 == homePages(plan, h.total)) settingsRow(c, ctx, m, h, bottom, h.focus == int(h.notes.size()));
  (void)chrome;
}

void body(Canvas& c, const Context& ctx, const Metrics& m, const Chrome&, const HeroSleep& p) {
  heroPicture(c, ctx, m, p.visual, p.hideTopicText);
}

void body(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome, const List& l) {
  int y = m.y0;
  if (l.heading && !m.top) {
    c.text(m.read, m.y0 + 4 + m.cap, text::fit(chrome.title, *m.body, m.readEnd - m.read), *m.body, Ink::Black);
    y += m.pitch();
  }
  const int count = visibleRows(ctx.settings, l.heading, !l.footer.empty());
  for (int i = l.first; i < int(l.rows.size()) && i < l.first + count; i++, y += m.pitch()) {
    const Row& row = l.rows[size_t(i)];
    const bool on = i == l.focus;
    if (on) c.box({m.x0, y, m.x1 - m.x0, m.row()}, Fill::Black, Corner::Small);
    const int baseline = y + m.inRow(m.row()), width = m.textEnd - m.text;
    std::string label = text::fit(row.label, *m.body, width);
    // Values give way first. Only where nothing at all would be left of one, the label is cut: a row must show its choice.
    if (!row.value.empty() && text::fit(row.value, *m.body, width - text::width(label, *m.body) - 4).size() <= 3 && text::width(row.value, *m.body) > width - text::width(label, *m.body) - 4)
      label = text::fit(row.label, *m.body, width - 4 - std::min(width / 2, text::width(row.brief.empty() ? row.value : row.brief, *m.body)));
    c.text(m.text, baseline, label, *m.body, solid(on));
    const int room = width - text::width(label, *m.body) - 4;
    const std::string& value = row.brief.empty() || text::width(row.value, *m.body) <= room ? row.value : row.brief;
    if (!value.empty() && room >= text::width("...", *m.body))
      right(c, m.textEnd, baseline, text::fit(value, *m.body, room), *m.body, row.solid ? solid(on) : light(on));
  }
  int baseline = y - m.pitch() + m.inRow(m.row()) + (l.apart ? 2 * m.cap + 2 : m.pitch() - 1);
  for (const std::string& n : l.notes) {
    baseline = paragraph(c, m.read, m.readEnd, baseline, m.pitch(), 196, n, *m.body, false, l.secondaryNotes ? light(false) : solid(false));
  }
  if (!l.footer.empty())
    c.text(m.text, m.last(), text::fit(l.footer, *m.body, m.textEnd - m.text), *m.body, Ink::LightBlack);
}

void body(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome, const Reading& r) {
  const bool heading = !r.heading.empty();
  if (heading && !m.top) {
    c.text(m.read, m.y0 + 4 + m.cap, text::fit(r.heading, *m.body, m.readEnd - m.read), *m.body, Ink::Black);
  } else if (!heading) {
    const std::string len = duration(r.seconds);
    if (m.top) {
      const int x = m.x0 + (chrome.other == Switch::None ? 28 : 54);
      const int baseline = 4 + m.cap;
      const int to = languageBadge(c, m, r.language, m.statusLeft(ctx.status) - 5, baseline, false);
      const font::Face& clock = text::width(len, *m.body) <= to - x ? *m.body : font::label;
      const int end = c.text(x, baseline - (m.cap - clock.cap) / 2, len, clock, Ink::Black);
      const int from = std::max(end + 8, m.x0 + 94);
      sketch(c, {from, 3, to - from, 15}, r.wave, r.number, false);
    } else {
      const int base = m.first();
      right(c, m.readEnd, base, len, *m.body, Ink::LightBlack);
      const int width = (m.x1 - m.x0) * 2 / 3 + 1, room = languageBadge(c, m, r.language, m.readEnd - text::width(len, *m.body) - 8, base, false) - m.read;
      sketch(c, {m.read, base - 1 - m.cap, std::min(width, room), m.cap + 1}, r.wave, r.number, false);
    }
  }
  int y = firstLine(m, heading);
  for (const std::string& line : r.lines) c.text(m.read, y, line, *m.body, Ink::Black), y += m.reading();
}

void body(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome, const Picture& p) {
  Rect r{m.x0 - 5, 0, m.x1 - m.x0 + 5, 200};
  if (m.top) {
    r = {0, 21, 200, 175};
    if (p.header) {
      Reading line;
      std::copy(std::begin(p.wave), std::end(p.wave), line.wave);
      line.seconds = p.seconds, line.number = p.seed;
      body(c, ctx, m, chrome, line);
    }
  } else if (m.column > 100) r = {m.x0, 0, m.x1 - m.x0 + 5, 200};
  topicPicture(c, inside(r), p.insights, p.seed, ctx.settings.style, model::TopicText::Few);
}

void body(Canvas& c, const Context& ctx, const Metrics& m, const Chrome&, const BatteryPage& b) {
  const int dy = m.top ? 16 : m.y0 - 4, half = m.read + (m.readEnd - m.read) / 2 + 1;
  c.text(m.read, 33 + dy, std::to_string(b.percent) + "%", font::numeral, Ink::Black);
  const std::string volts = std::to_string(b.millivolts / 1000) + "." + two(b.millivolts % 1000 / 10) + " V";
  c.text(half, 10 + m.cap + dy, volts, *m.body, Ink::Black);
  c.text(half, 31 + m.cap + dy, text::fit(b.left, *m.body, m.readEnd - half), *m.body, Ink::Black);
  if (!b.empty.empty()) {
    c.text(m.read, 90 + dy, text::fit(b.empty, *m.body, m.readEnd - m.read), *m.body, Ink::Black);
    return;
  }
  const int full = 59 + dy, none = m.top ? 163 : m.last() - 5 - m.cap;
  graph(c, m.x0, m.x1, full, none, b.points, b.begin, b.end);
  const std::string end = label(S::Now, ctx.settings);
  std::string from = b.from;                         // without the time of day where both do not fit
  if (text::width(from, *m.body) + 6 + text::width(end, *m.body) > m.readEnd - m.read) from = from.substr(0, from.find(' '));
  c.text(m.read, none + 5 + m.cap, from, *m.body, Ink::Black);
  right(c, m.readEnd, none + 5 + m.cap, end, *m.body, Ink::Black);
}

constexpr Fill kParts[] = {Fill::Black, Fill::Grey, Fill::Lines, Fill::Diagonal, Fill::White};

void body(Canvas& c, const Context& ctx, const Metrics& m, const Chrome&, const StoragePage& s) {
  const model::Language l = ctx.settings.language;
  const int dy = m.top ? 17 : m.y0 - 4, end = m.x1, tall = m.top ? 16 : 24;
  // A size that is cut says nothing, so the pair gets shorter forms instead: 45.1 GB OF 64.0 GB, 45.1 GB / 64.0 GB,
  // 45.1 GB /64GB, and at last whole numbers with one unit: 355 / 444GB.
  std::string used = bytes(s.used), of = (ctx.settings.capitals ? text::upper(tr(S::Of, l)) : std::string(tr(S::Of, l))) + " " + bytes(s.total);
  int x = 0;
  const auto fits = [&] {
    x = m.read + text::width(used, *m.title);
    return x + 8 + text::width(of, *m.body) <= m.readEnd;
  };
  const auto whole = [](uint64_t n) { return std::to_string((n + 500000000ull) / 1000000000ull); };
  if (!fits()) of = "/ " + bytes(s.total);
  if (!fits() && s.total < 1000000000ull) of = "/" + std::to_string(s.total / 1000000) + "MB";
  if (!fits() && s.total >= 1000000000ull) {
    of = "/" + whole(s.total) + "GB";
    if (!fits() && s.used >= 1000000000ull) used = whole(s.used), fits();
  }
  c.text(m.read, 28 + dy, used, *m.title, Ink::Black);
  c.text(x + 8, 28 + dy, of, *m.body, Ink::Black);
  const Rect bar{m.x0, 35 + dy, end - m.x0, tall};
  int at = bar.x + 1;
  for (int i = 0; i < 4; i++) {
    if (!s.parts[i] || !s.total) continue;
    int w = int(s.parts[i] * uint64_t(bar.w - 2) / s.total);
    if (w < 3) w = 3;                                // a small share stays visible
    if (at + w > bar.right() - 1) w = bar.right() - 1 - at;
    c.fill({at, bar.y, w, bar.h}, kParts[i]);
    at += w;
  }
  c.outline(bar);
  static const S names[] = {S::Recordings, S::Generated, S::Screenshots, S::Other, S::Free};
  int y = 44 + dy + tall + m.cap;
  const int step = !m.top ? std::min(m.cap + 14, (m.last() - y) / 4) : m.large ? 21 : m.cap + 7;
  for (int i = 0; i < 5; i++, y += step) {
    const Rect swatch{m.x0, y - m.cap / 2 - 6, 10, 10};
    c.fill(swatch, kParts[i]);
    c.outline(swatch);
    const std::string size = bytes(s.parts[i]);
    const int room = m.readEnd - text::width(size, *m.body) - 4 - (m.x0 + 15);
    c.text(m.x0 + 15, y, text::fit(label(names[i], ctx.settings), *m.body, room), *m.body, Ink::Black);
    right(c, m.readEnd, y, size, *m.body, Ink::Black);
  }
}

void body(Canvas& c, const Context&, const Metrics& m, const Chrome&, const CardPage& p) {
  int y = m.y0 + 5 + m.cap;
  for (const Row& r : p.rows) {
    c.text(m.read, y, r.label, *m.body, Ink::Black);
    right(c, m.readEnd, y, text::fit(r.value, *m.body, m.readEnd - m.read - text::width(r.label, *m.body) - 4), *m.body, Ink::Black);
    y += m.cap + 8;
  }
  c.hline(m.read, m.x1, y - m.cap + 4, 1);
  paragraph(c, m.read, m.readEnd, y + 10, m.cap + 6, 192, p.hint, *m.body, false, p.warning ? solid(false) : light(false));
}

// Notices and explanations always use Barlow (spec 3.6), so that a page holds the whole text in every font.
void body(Canvas& c, const Context&, const Metrics& m, const Chrome&, const Message& p) {
  // A question must show every word beside its answers. Only one that is too long for Large is set in Medium.
  const int foot = p.footer.empty() ? 0 : m.cap + 14;  // the line, the air and one row of text
  const int last = (m.top ? 192 : m.y1) - foot, rows = int(p.choices.size()) * m.pitch();
  if (foot) {
    const int baseline = m.y1 - 4;
    c.hline(m.text, m.textEnd, baseline - m.cap - 8, 2);
    switchText(c, m.text, baseline, p.footer, hintFace(p.footer, *m.body, m.textEnd - m.text), Ink::LightBlack);
  }
  bool large = m.large;
  if (large && rows) {
    int need = m.y0 + 4 + font::title_l.cap + int(text::wrap(p.title, font::title_l, m.readEnd - m.read).size()) * (font::title_l.cap + 8);
    for (const std::string& s : p.body) need += int(text::wrap(s, font::barlow_l, m.readEnd - m.read).size()) * (font::barlow_l.cap + 6) + 5;
    large = need - font::title_l.cap <= last - rows;
  }
  const font::Face& f = large ? font::barlow_l : font::barlow_m;
  const font::Face& t = large ? font::title_l : font::title_m;
  const int step = f.cap + 6;
  int y = m.y0 + 4 + t.cap;
  if (p.centered) y = 60;
  y = paragraph(c, m.read, m.readEnd, y, t.cap + 8, last, p.title, t, p.centered);
  y += 2 + f.cap - t.cap;
  for (const std::string& s : p.body) y = paragraph(c, m.read, m.readEnd, y, step, last - rows, s, f, p.centered) + 5;
  if (p.choices.empty()) return;
  int top = (m.top ? 195 : m.y1) - foot - rows;                           // choices stay at the bottom, where the eye ends
  if (y - f.cap + 4 < top - 20) top = y - f.cap + 6;
  for (size_t i = 0; i < p.choices.size(); i++, top += m.pitch()) {
    const bool on = int(i) == p.focus;
    if (on) c.box({m.x0, top, m.x1 - m.x0, m.row()}, Fill::Black, Corner::Small);
    c.text(m.text, top + m.inRow(m.row()), text::fit(p.choices[i], *m.body, m.textEnd - m.text), *m.body, solid(on));
  }
}

void body(Canvas& c, const Context&, const Metrics& m, const Chrome&, const RadioPage& r) {
  const int y0 = m.y0 + 4;
  c.text(m.read, y0 + m.cap, text::fit(r.station, *m.body, m.readEnd - m.read), *m.body, Ink::LightBlack);
  const int from = y0 + m.cap + 14, last = 160 + m.lower();
  const font::Face& f = largest(r.title, m, m.readEnd - m.read, last - from);
  paragraph(c, m.read, m.readEnd, from + f.cap, f.cap + 9, last, r.title, f);
  // Five growing dots: the volume. In the middle of the page, on one line with the battery ring of the side column.
  constexpr int kGap = 7, kWidth = 7 + 9 + 11 + 13 + 15 + 4 * kGap;
  int x = (m.x0 + m.x1 - kWidth + 1) / 2;
  for (int i = 1; i <= 5; i++) {
    const int d = 5 + 2 * i, cy = 176 + m.lower();
    for (int dy = 0; dy < d; dy++)
      for (int dx = 0; dx < d; dx++) {
        const int a = 2 * dx - d + 1, b = 2 * dy - d + 1, q = a * a + b * b;
        if (q <= d * d && (i * 20 <= r.volume || q > (d - 3) * (d - 3))) c.set(x + dx, cy - d / 2 + dy, true);
      }
    x += d + kGap;
  }
}

void body(Canvas& c, const Context&, const Metrics&, const Chrome&, const NoCard& n) {
  // A card with its cut corner and contacts.
  const int x = 78, y = 48;
  c.box({x, y, 44, 56}, Fill::Black, Corner::Medium);
  c.box({x + 3, y + 3, 38, 50}, Fill::White, Corner::Small);
  for (int i = 0; i < 14; i++) c.fill({x, y + i, 14 - i, 1}, Fill::White);
  c.line(x + 13, y + 1, x, y + 14, Ink::Black, 3);
  for (int i = 0; i < 4; i++) c.fill({x + 16 + i * 6, y + 7, 3, 9}, Fill::Black);
  paragraph(c, 14, 186, 132, 24, 190, n.text, font::barlow_l, true);
}

void body(Canvas& c, const Context& ctx, const Metrics&, const Chrome&, const Charge& p) {
  const model::Language l = ctx.settings.language;
  centered(c, 0, 200, 44, std::to_string(p.percent) + "%", font::numeral, Ink::Black);
  centered(c, 0, 200, 74, tr(S::ChargeNow, l), font::title_l, Ink::Black);
  centered(c, 0, 200, 97, std::string(tr(S::BatteryLow, l)) + ", " + std::string(tr(S::UpdatesOff, l)), font::barlow_m, Ink::Black);
  graph(c, 14, 186, 110, 186, p.points, p.begin, p.end);
}

void body(Canvas& c, const Context& ctx, const Metrics&, const Chrome&, const TopicPicture& p) {
  topicPicture(c, inside({0, 0, 200, 200}), p.insights, p.seed, ctx.settings.style, ctx.settings.topicText);
}

}  // namespace

void graph(Canvas& c, int x0, int x1, int full, int empty, const std::vector<Point>& p, int64_t begin, int64_t end) {
  const int h = empty - full;
  c.hline(x0, x1 - 2, full, 3);
  c.hline(x0, x1 - 2, full + h / 2, 3);
  for (int x = x0; x < x1; x++) if ((x - x0) % 7 < 4) c.set(x, full + h * 9 / 10, true);
  c.hline(x0, x1, empty - 1, 1);
  if (p.empty() || end <= begin) return;
  int px = 0, py = 0;
  bool have = false;
  for (const Point& q : p) {
    if (q.t < begin || q.t > end) continue;
    const int x = x0 + int((q.t - begin) * (x1 - 1 - x0 - 3) / (end - begin));
    const int y = full + h * (100 - q.percent) / 100;
    if (have) c.line(px, py, x, y, Ink::Black, 3);
    px = x, py = y, have = true;
  }
  if (have) c.fill({px - 2, py - 1, 5, 3}, Fill::Black), c.fill({px - 1, py - 2, 3, 5}, Fill::Black);
}

void draw(Canvas& c, const Context& ctx, const Chrome& chrome, const Body& b) {
  c.clear();
  const Metrics m = metrics(ctx.settings);
  std::visit([&](const auto& x) { body(c, ctx, m, chrome, x); }, b);
  const bool plain = std::holds_alternative<NoCard>(b) || std::holds_alternative<Charge>(b) || std::holds_alternative<TopicPicture>(b) || std::holds_alternative<HeroSleep>(b);
  const auto* reading = std::get_if<Reading>(&b);
  const auto* picture = std::get_if<Picture>(&b);
  if (!plain) drawChrome(c, ctx, m, chrome, (reading && reading->heading.empty()) || (picture && picture->header));
  drawNotice(c, ctx, m, chrome);
}

}  // namespace ui
