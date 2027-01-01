// AC-UI-12, REQ-VIS-5: every Settings page and the storage legend in every font, size, margin, navigation and language,
// with every option. Reads what is drawn, not what was meant to be drawn.
#include <algorithm>
#include <array>
#include <set>

#include "app/pages.h"
#include "core/ui/metrics.h"
#include "core/ui/screens.h"
#include "core/ui/strings.h"
#include "tests/check.h"
#include "tests/device/kit.h"

namespace {
struct Text { int x, end, baseline; std::string is; const font::Face* face; };
std::vector<Text> seen;
void note(int x, int baseline, int end, std::string_view t, const font::Face& f) {
  if (!t.empty()) seen.push_back({x, end, baseline, std::string(t), &f});
}
std::string where;
int bad = 0, pages = 0, cut = 0;
void wrong(const std::string& what) {
  if (bad++ < 12) std::printf("  %s: %s\n", where.c_str(), what.c_str());
}
bool shortOf(const std::string& drawn, const std::string& full) {
  return drawn == full || (drawn.size() > 3 && drawn.ends_with("...") && full.starts_with(drawn.substr(0, drawn.size() - 3)));
}
std::vector<Text> show(const model::Settings& s, const ui::Body& body, const std::string& title) {
  gfx::Canvas c;
  ui::Context ctx;
  ctx.settings = s;
  ui::Chrome chrome;
  chrome.select = ui::Select::Back, chrome.other = ui::Switch::Next, chrome.title = title;
  seen.clear();
  gfx::Canvas::observer = note;
  c.clear(), ui::draw(c, ctx, chrome, body);
  gfx::Canvas::observer = nullptr;
  pages++;
  // No two texts on one line touch, and nothing leaves the screen.
  for (const Text& a : seen) {
    if (a.x < 0 || a.end > 200 || a.baseline > 200) wrong("outside the screen: " + a.is);
    for (const Text& b : seen) if (&a != &b && a.baseline == b.baseline && a.x <= b.x && a.end + 4 > b.x) wrong("touch: " + a.is + " | " + b.is);
  }
  return seen;
}
template <class F> void everySetup(F&& f) {
  for (int i = 0; i < 4 * 2 * 3 * 3 * 2 * 2; i++) {
    model::Settings s;
    s.face = model::Face(i % 4), s.size = model::Size(i / 4 % 2), s.margin = model::Margin(i / 8 % 3);
    s.navigation = model::Navigation(i / 24 % 3), s.language = model::Language(i / 72 % 2), s.capitals = i < 144;
    where = "font " + std::to_string(i % 4) + " size " + std::to_string(i / 4 % 2) + " margin " + std::to_string(i / 8 % 3) + " nav " +
            std::to_string(i / 24 % 3) + " language " + std::to_string(i / 72 % 2) + " capitals " + std::to_string(i < 144);
    f(s);
  }
}
void list(const model::Settings& s, app::Sheet sheet, const app::Facts& facts) {
  ui::List l;
  l.heading = false;
  for (const app::Item i : app::items(sheet, s)) l.rows.push_back(app::row(i, s, facts));
  l.notes = {std::string(ui::tr(ui::S::HoldForHome, s.language))};
  app::withBack(l, s);
  const int fits = ui::visibleRows(s, l.heading);
  for (int first = 0;; first += std::max(1, int(l.rows.size()) - fits)) {
    l.first = first, l.focus = first;
    const auto texts = show(s, l, "");
    const int count = std::min(int(l.rows.size()) - first, fits);
    size_t at = 0;
    for (int i = first; i < first + count; i++) {
      const ui::Row& r = l.rows[size_t(i)];
      if (at >= texts.size() || !shortOf(texts[at].is, r.label)) { wrong("row without its label: " + r.label); break; }
      const Text label = texts[at++];
      if (label.is != r.label) {                       // allowed only where the value would have vanished
        const auto w = [&](const std::string& t) { return text::width(t, *label.face); };
        const int row = (texts[at].baseline == label.baseline ? texts[at].end : 200) - label.x;
        if (text::fit(r.value, *label.face, row - w(r.label) - 4).size() > 3) wrong("shortens the label, not the value: " + label.is);
        cut++;
      }
      if (r.value.empty()) continue;
      if (at >= texts.size() || texts[at].baseline != label.baseline || !(shortOf(texts[at].is, r.value) || shortOf(texts[at].is, r.brief))) {
        wrong("no value beside " + r.label + ": " + r.value);
        continue;
      }
      if (texts[at].face != label.face) wrong("another type size: " + r.value);
      at++;
    }
    if (first + fits >= int(l.rows.size())) break;
  }
}
}  // namespace

TEST(hero_style_is_in_main_settings_and_sleep_only_sets_the_time) {
  model::Settings settings;
  settings.home = model::Home::Hero;
  const auto main = app::items(app::Sheet::Main, settings);
  CHECK(!main.empty() && main.front() == app::Item::Style);
  const std::vector sleep{app::Item::SleepAfter, app::Item::SleepNow};
  CHECK(app::items(app::Sheet::Sleep, settings) == sleep);
  const auto style = settings.style;
  CHECK(app::change(app::Item::Style, settings));
  CHECK(settings.style != style);
  // Where Home is a list, the drawing has its own page of words, so Sleep offers them.
  settings.home = model::Home::List;
  CHECK(app::items(app::Sheet::Main, settings).front() == app::Item::Style);
  CHECK(app::items(app::Sheet::Sleep, settings).front() == app::Item::TopicText);
}

TEST(no_speech_fits_below_the_note_menu) {
  bad = pages = 0;
  everySetup([](const model::Settings& s) {
    ui::List list;
    for (const auto item : {ui::S::Back, ui::S::Play, ui::S::Delete})
      list.rows.push_back({std::string(ui::tr(item, s.language)), {}});
    list.footer = ui::tr(ui::S::NoSpeech, s.language);
    const auto lines = show(s, list, "");
    if (lines.size() != 4 || lines.back().is != list.footer || lines.back().baseline != ui::metrics(s).last())
      wrong("the no-speech status is missing from the bottom");
  });
  CHECK_EQ(bad, 0);
}

TEST(AC_UI_12_every_settings_page_in_every_setup) {
  bad = pages = 0;
  app::Facts facts;
  facts.battery = 100, facts.storage = 100, facts.brief = "NO WI-FI", facts.network = "A rather long network name 5G";
  everySetup([&](const model::Settings& start) {
    for (int p = 0; p < 6; p++) {
      const auto sheet = app::Sheet(p);
      std::set<std::string> done;                    // every option of every row, with both kinds of Home
      for (const auto home : {model::Home::List, model::Home::Hero}) {
        model::Settings base = start;
        base.home = home;
        list(base, sheet, facts);
        for (const app::Item i : app::items(sheet, base)) {
          if (i == app::Item::Font || i == app::Item::Size || i == app::Item::Margin || i == app::Item::Navigation) continue;   // are setups
          model::Settings s = base;
          for (int n = 0; n < 6 && app::change(i, s); n++) if (done.insert(s.pack()).second) list(s, sheet, facts);
        }
        if (sheet != app::Sheet::Sleep) break;
      }
    }
  });
  std::printf("  %d settings pages, %d rows with a shortened label\n", pages, cut);
  CHECK_EQ(bad, 0);
}
TEST(AC_UI_12_storage_legend_in_every_setup) {
  bad = pages = 0;
  everySetup([&](const model::Settings& s) {
    for (const uint64_t size : {999'000'000ull, 199'800'000ull, 1'000ull, 88'800'000'000ull, 9'900'000'000ull, 0ull}) {
      ui::StoragePage p;
      p.total = std::max<uint64_t>(size * 5, 1), p.used = size * 4;
      for (uint64_t& x : p.parts) x = size;
      const auto texts = show(s, p, "");
      int sizes = 0;
      const std::string some = texts.empty() ? "" : texts.back().is;
      for (const Text& t : texts) sizes += t.is == some;
      if (sizes < 5) wrong("a size is missing or shortened: " + some);
      for (const Text& t : texts) if (t.is.find('/') != std::string::npos && t.is.find("...") != std::string::npos) wrong("the size of the card is cut: " + t.is);
      if (texts.size() != 12) wrong(std::to_string(texts.size()) + " texts instead of 12");
    }
  });
  std::printf("  %d storage pages\n", pages);
  CHECK_EQ(bad, 0);
}
TEST(AC_UI_12_battery_page_in_every_setup) {
  bad = pages = 0;
  everySetup([&](const model::Settings& s) {
    for (const char* from : {"06-17 02:41", "02:41", "12-31 23:59"}) {
      ui::BatteryPage p;
      p.percent = 100, p.millivolts = 4200, p.left = "~21 D", p.from = from, p.begin = 0, p.end = 86400;
      p.points = {{0, 100}, {86400, 5}};
      show(s, p, "");
    }
  });
  CHECK_EQ(bad, 0);
}
TEST(connection_symbols_independently_show_all_eight_states) {
  bad = pages = 0;
  everySetup([](const model::Settings& s) {
    ui::Context ctx;
    ctx.settings = s;
    ui::Chrome chrome;
    chrome.select = ui::Select::Back;
    chrome.other = ui::Switch::Next;
    chrome.notice = "Connection status";
    const ui::Metrics m = ui::metrics(s);
    const int left = m.top ? m.connectionLeft() : m.column + (21 - ui::kStatusSize) / 2;
    const int top = m.top ? 1 : m.y1 - ui::kStatusSize - 2;
    for (int mask = 7; mask >= 0; mask--) {
      ctx.status.bluetooth = (mask & 1) != 0;
      ctx.status.wifi = (mask & 2) != 0;
      ctx.status.computer = (mask & 4) != 0;
      gfx::Canvas canvas;
      ui::draw(canvas, ctx, chrome, ui::Reading{});
      const bool stacked = ctx.status.computer && (mask & 3);
      const int wirelessLeft = left - (m.top && stacked ? ui::kStatusPitch : 0);
      const int wirelessTop = top - (!m.top && stacked ? ui::kStatusPitch : 0);
      const auto black = [&](int x, int y) { return canvas.black(wirelessLeft + x, wirelessTop + y); };
      switch (mask & 3) {
        case 0:
          if (!ctx.status.computer && (!black(15, 2) || !black(3, 16)))
            wrong("the leaf is missing from the connection slot when offline");
          if (ctx.status.computer && !m.top)
            for (int y = 0; y < ui::kStatusSize; y++)
              for (int x = 0; x < ui::kStatusSize; x++)
                if (canvas.black(left + x, top - ui::kStatusPitch + y))
                  wrong("an inactive wireless symbol is visible");
          break;
        case 1:
          if (!black(9, 1) || !black(9, 17) || black(10, 9))
            wrong("the large Bluetooth symbol needs a centered, thin stem");
          break;
        case 2:
          if (!black(1, 8) || !black(17, 8) || !black(9, 14) || black(9, 15))
            wrong("the large Wi-Fi symbol needs centered, thin arcs");
          break;
        case 3:
          if (!black(4, 6) || !black(14, 5) || black(9, 9))
            wrong("the two small wireless symbols must appear side by side");
          break;
      }
      const bool hasComputer = canvas.black(left + 3, top + 4) && canvas.black(left + 1, top + 15);
      if (hasComputer != ctx.status.computer) wrong("the computer symbol shows the wrong USB state");
    }
  });
  CHECK_EQ(bad, 0);
}

TEST(S4_09_page_marks) {
  const auto draw = [](model::Navigation nav, int page, int of) {
    gfx::Canvas c;
    ui::Context ctx;
    ctx.settings.navigation = nav;
    ui::Chrome chrome;
    chrome.select = ui::Select::Back, chrome.page = page, chrome.pages = of;
    c.clear(), ui::draw(c, ctx, chrome, ui::Reading{});
    return c;
  };
  for (const int of : {1, 2, 5, 6, 12}) for (int page = 0; page < of; page++) {
    // Top: a line at the bottom edge, solid for the part on screen and dotted for the rest.
    const gfx::Canvas top = draw(model::Navigation::Top, page, of);
    int solid = 0, dotted = 0;
    for (int x = 0; x < 200; x++) solid += top.black(x, 199), dotted += top.black(x, 198);
    if (of == 1) CHECK_EQ(solid + dotted, 0);
    else {
      CHECK(solid >= 200 / of && solid <= 200 / of + 1 && dotted > solid);
      CHECK(top.black(200 * page / of, 199));
    }
    // Side: up to five dots, one of them full, smaller at an end where more of follow.
    for (const auto nav : {model::Navigation::Left, model::Navigation::Right}) {
      const gfx::Canvas with = draw(nav, page, of), without = draw(nav, 0, 1);
      std::vector<int> sizes;                          // of each dot, from top to bottom
      for (int y = 0, run = 0; y <= 200; y++) {
        int row = 0;
        for (int x = 0; x < 200; x++) row += with.black(x, y) && !without.black(x, y);
        if (row) run += row;
        else if (run) sizes.push_back(run), run = 0;
      }
      CHECK_EQ(int(sizes.size()), of == 1 ? 0 : std::min(of, 5));
      if (of <= 5) continue;
      const int full = *std::max_element(sizes.begin(), sizes.end());
      CHECK_EQ(int(std::count(sizes.begin(), sizes.end(), full)), 1);
      CHECK_EQ(sizes.front() < sizes[page > 2 && page < of - 2 ? 1 : size_t(page > 2 ? 1 : 3)], page > 2);
      CHECK_EQ(sizes.back() < sizes[page > 2 ? 1 : 3], page < of - 3);
    }
  }
}
TEST(footer_hints_use_less_ink_than_warnings) {
  const auto ink = [](const ui::Body& body) {
    gfx::Canvas c;
    ui::draw(c, {}, {}, body);
    int count = 0;
    for (int y = 0; y < 200; y++)
      for (int x = 0; x < 200; x++) count += c.black(x, y);
    return count;
  };
  ui::List list;
  list.rows.push_back({"Back", {}});
  list.notes = {"Hold Switch: Home"};
  const int hint = ink(list);
  list.secondaryNotes = false;
  CHECK(hint < ink(list));
  ui::CardPage card;
  card.hint = "Card OK";
  const int status = ink(card);
  card.warning = true;
  CHECK(status < ink(card));
}

TEST(settings_hint_stays_visible_when_a_note_is_selected) {
  bad = pages = 0;
  everySetup([](model::Settings s) {
    s.home = model::Home::Hero;
    ui::Home h;
    h.page = 1;
    h.total = ui::homePlan(s).first + 1;
    h.notes.resize(1);
    h.notes.front().number = 1;
    for (int focus : {0, 1}) {
      h.focus = focus;
      const auto lines = show(s, h, "");
      std::string hint(ui::tr(ui::S::HoldSwitch, s.language));       // the last words; the pill between is no text
      if (hint.back() != ui::kSwitch) hint = hint.substr(hint.rfind(ui::kSwitch) + 1);
      std::erase(hint, ui::kSwitch);
      while (!hint.empty() && hint.back() == ' ') hint.pop_back();
      while (!hint.empty() && hint.front() == ' ') hint.erase(0, 1);
      if (lines.empty() || !shortOf(lines.back().is, hint)) wrong("missing Settings hint");
    }
  });
  CHECK_EQ(bad, 0);
}

TEST(S4_09_notes_on_a_screen) {
  model::Settings s = kit::plain();
  using model::Navigation, model::Size;
  const auto rows = [&](Navigation n, Size z) { s.navigation = n, s.size = z; const auto p = ui::homePlan(s); return p.first * 10 + p.later; };
  CHECK_EQ(rows(Navigation::Top, Size::Medium), 34);   // Record and three, then four
  CHECK_EQ(rows(Navigation::Left, Size::Medium), 44);
  CHECK_EQ(rows(Navigation::Right, Size::Medium), 44);
  CHECK_EQ(rows(Navigation::Top, Size::Large), 33);
  CHECK_EQ(rows(Navigation::Left, Size::Large), 34);
  CHECK_EQ(rows(Navigation::Right, Size::Large), 34);
}

TEST(home_list_record_and_last_note_align_to_the_page) {
  bad = pages = 0;
  everySetup([](model::Settings s) {
    s.home = model::Home::List;
    const auto m = ui::metrics(s);
    const int count = ui::homePlan(s).first;
    ui::Home h;
    h.total = uint32_t(count + 1);
    for (int i = 0; i < count; i++) {
      model::Note n;
      n.number = uint32_t(i + 1);
      n.text = model::TextState::Done;
      n.title = "Sample";
      n.preview = "Preview";
      h.notes.push_back(n);
    }
    const auto texts = show(s, h, "");
    int last = -1;
    for (const auto& t : texts) if (t.is == "Preview") last = std::max(last, t.baseline);
    if (last != m.y1 - 7) wrong("last preview is not aligned to the bottom");
    if (!m.top && m.large && s.margin == model::Margin::None) {
      const auto record = ui::tr(ui::S::Record, s.language);
      const auto row = std::find_if(texts.begin(), texts.end(), [&](const Text& t) { return t.is == record; });
      if (row == texts.end() || row->baseline <= m.y0 + m.cap + 3) wrong("the Record cell is not tall");
      else {
        ui::Context ctx;
        ctx.settings = s;
        ui::Chrome chrome;
        chrome.select = ui::Select::Open;
        chrome.other = ui::Switch::Next;
        h.focus = count - 1;
        gfx::Canvas canvas;
        ui::draw(canvas, ctx, chrome, h);
        if (!canvas.black(m.column + 10, m.y0) || !canvas.black(m.column + 10, m.y0 + 23))
          wrong("the button hints are not at the top");
        const auto sameHints = [&](const ui::Body& body) {
          gfx::Canvas other;
          ui::draw(other, ctx, chrome, body);
          for (int y = m.y0; y < m.y0 + 80; y++)
            for (int x = m.column; x < m.column + 21; x++)
              if (other.black(x, y) != canvas.black(x, y)) return false;
          return true;
        };
        h.page = 1;
        h.focus = 0;
        if (!sameHints(h) || !sameHints(ui::List{}) || !sameHints(ui::Reading{}))
          wrong("the button hints move between screens");
        const auto continuation = show(s, h, "");
        const int firstBaseline = m.y0 + (21 + m.cap) / 2;
        if (std::none_of(continuation.begin(), continuation.end(), [&](const Text& t) {
              return t.is == "Sample" && t.baseline == firstBaseline;
            }))
          wrong("the first note title does not line up with Select");
        const int focusTop = last - 2 * m.cap - 11;
        if (!canvas.black(m.x0 + 8, focusTop) || canvas.black(m.x0 + 8, focusTop - 1))
          wrong("the selected row has the wrong top padding");
        if (!canvas.black(m.x0 + 8, m.y1 - 1))
          wrong("the selected row is missing its bottom padding");
      }
    }
  });
  CHECK_EQ(bad, 0);
}

TEST(a_note_keeps_its_large_drawing_when_it_gets_a_title) {
  bad = pages = 0;
  const std::string titles[] = {"Tee", "Lighthouse door", "庭の壁と新しいベンチの計画", "A much longer title about everything we could paint, build and repair next summer"};
  everySetup([&](const model::Settings& base) {
    for (const std::string& title : titles) {
      model::Settings s = base;
      s.home = model::Home::Hero;
      model::Note n;
      n.number = 42, n.created = 1782900000, n.samples = 700000, n.text = model::TextState::Done, n.title = title, n.preview = "The text itself";
      for (int i = 0; i < model::kWaveBars; i++) n.wave[i] = uint8_t(3 + i * 7 % 12);
      ui::Home h;
      h.total = 1, h.notes = {n};
      ui::Context ctx;
      ctx.settings = s, ctx.utc = ctx.now = n.created + 59 * 60;
      gfx::Canvas c;
      seen.clear(), gfx::Canvas::observer = note;
      ui::draw(c, ctx, {}, h);
      gfx::Canvas::observer = nullptr, pages++;
      const Text* age = nullptr;
      for (const Text& t : seen) {
        if (t.is == "59m") age = &t;
        if (t.is == n.preview) wrong("the text is shown beside its title");
      }
      if (!age) { wrong("no age"); continue; }
      int captions = 0;
      for (const Text& t : seen) {
        if (t.x < 0 || t.end > 200) wrong("outside the screen: " + t.is);
        if (!shortOf(t.is, title)) continue;
        captions++;
        if (t.baseline != age->baseline || t.face != ui::metrics(s).body || t.end + 4 > age->x)
          wrong("title does not fit beside the age: " + t.is);
      }
      if (captions != 1) wrong("expected one title: " + title);
      h.notes.front().text = model::TextState::None;
      gfx::Canvas before;
      ui::draw(before, ctx, {}, h);
      bool same = true;
      for (int y = 0; y < age->baseline - ui::metrics(s).cap - 5; y++)
        for (int x = 0; x < 200; x++) same &= c.black(x, y) == before.black(x, y);
      if (!same) wrong("the drawing changed when the note got a title");
      const int footer = age->baseline;
      h.notes.front().text = model::TextState::Done;
      h.visual.emplace();
      h.visual->seed = n.number;
      h.visual->insights.title = h.visual->insights.center = title;
      ctx.settings.topicText = model::TopicText::Title;
      seen.clear(), gfx::Canvas::observer = note;
      ui::draw(c, ctx, {}, h);
      gfx::Canvas::observer = nullptr;
      if (std::any_of(seen.begin(), seen.end(), [&](const Text& t) {
            return t.baseline == footer && t.is != "59m";
          }))
        wrong("the widget repeats its title in the footer");
    }
  });
  printf("  %d pages, %d problems\n", pages, bad);
  CHECK_EQ(bad, 0);
}
TEST(a_translated_note_shows_the_language_it_was_spoken_in) {
  bad = pages = 0;
  everySetup([&](const model::Settings& base) {
    for (int page = 0; page < 3; page++) {            // Home with one large note, Home as a list, the note itself
      model::Settings s = base;
      s.home = page == 1 ? model::Home::List : model::Home::Hero;
      model::Note n;
      n.number = 42, n.created = 1782900000, n.samples = 5025 * 16000, n.text = model::TextState::Done, n.title = "Paint the lighthouse door again", n.preview = "The text itself";
      n.category = "Idea", n.language = "ja", n.translation = model::Translation::Done;
      for (int i = 0; i < model::kWaveBars; i++) n.wave[i] = uint8_t(3 + i * 7 % 12);
      ui::Body body;
      if (page < 2) {
        ui::Home h;
        h.total = 3, h.notes = {n, n, n}, h.focus = 1;
        h.notes.resize(page == 0 ? 1 : std::min(3, ui::homePlan(s).first));
        body = h;
      } else {
        ui::Reading r;
        std::copy(std::begin(n.wave), std::end(n.wave), r.wave);
        r.seconds = n.seconds(), r.language = "ja", r.lines = {"The text itself"};
        body = r;
      }
      ui::Context ctx;
      ctx.settings = s, ctx.utc = ctx.now = n.created + 59 * 60;
      gfx::Canvas c;
      seen.clear(), gfx::Canvas::observer = note;
      ui::draw(c, ctx, {}, body);
      gfx::Canvas::observer = nullptr, pages++;
      int signs = 0, ages = 0, categories = 0;
      for (const Text& a : seen) {
        signs += a.is == "JP";
        categories += a.is == "Idea";
        if (a.is == "59m") {
          ages++;
          if (page == 1 && std::none_of(seen.begin(), seen.end(), [&](const Text& t) {
                return t.baseline == a.baseline && shortOf(t.is, n.title) && t.end + 4 <= a.x;
              }))
            wrong("the age is not beside the title");
        }
        if (a.x < 0 || a.end > 200) wrong("outside the screen: " + a.is);
        for (const Text& b : seen) if (a.is != b.is && std::abs(a.baseline - b.baseline) < 6 && a.x <= b.x && a.end + 3 > b.x) wrong("touch: " + a.is + " | " + b.is);
      }
      if (page == 1 && ages != int(std::get<ui::Home>(body).notes.size())) wrong("an age is missing from the list");
      if (page == 1 && categories != int(std::get<ui::Home>(body).notes.size())) wrong("a category is missing from the list");
      if (signs != (page < 2 ? int(std::get<ui::Home>(body).notes.size()) : 1)) wrong("the sign is missing");
    }
  });
  printf("  %d pages, %d problems\n", pages, bad);
  CHECK_EQ(bad, 0);
}
TEST(a_recording_without_text_has_its_own_drawing) {
  bad = pages = 0;
  const auto recording = [](uint32_t number, model::TextState text, uint32_t seconds, int loud) {
    model::Note n;
    n.number = number, n.created = 1782900000, n.samples = seconds * 16000, n.text = text;
    for (int i = 0; i < model::kWaveBars; i++) n.wave[i] = uint8_t(loud * (3 + i * 7 % 5) / 7);
    return n;
  };
  const auto draw = [](const model::Settings& s, const model::Note& n, int focus, uint32_t busy) {
    ui::Home h;
    h.total = 1, h.focus = focus, h.notes = {n}, h.busyNote = busy;
    ui::Context ctx;
    ctx.settings = s, ctx.utc = ctx.now = n.created + 59 * 60;
    gfx::Canvas c;
    seen.clear(), gfx::Canvas::observer = note;
    ui::draw(c, ctx, {}, h);
    gfx::Canvas::observer = nullptr, pages++;
    return c;
  };
  everySetup([&](const model::Settings& base) {
    for (const auto home : {model::Home::Hero, model::Home::List})
      for (const uint32_t number : {41u, 42u})
        for (int state = 0; state < 5; state++) {
          model::Settings s = base;
          s.home = home;
          const auto text = state == 1 ? model::TextState::NoSpeech : state == 2 ? model::TextState::Failed : model::TextState::None;
          const auto n = recording(number, text, state == 4 ? 5025 : 42, 15);
          const gfx::Canvas c = draw(s, n, state == 3 ? 0 : -1, state == 3 ? number : 0);
          for (const Text& a : seen) {
            if (a.x < 0 || a.end > 200 || a.baseline > 200) wrong("outside the screen: " + a.is);
            // Words are cut only where they have the whole line: a wide font in Large with a wide margin.
            if ((home == model::Home::Hero || state != 3) && a.is.ends_with("..."))
              for (const Text& b : seen) if (&a != &b && a.baseline == b.baseline) wrong("cut beside " + b.is + ": " + a.is);
            for (const Text& b : seen) if (a.is != b.is && a.baseline == b.baseline && a.x <= b.x && a.end + 4 > b.x) wrong("touch: " + a.is + " | " + b.is);
          }
          if (home == model::Home::List) {
            if (state == 1 || state == 2) {
              auto pending = n;
              pending.text = model::TextState::None;
              if (!(c == draw(s, pending, -1, 0))) wrong("the result changed the list row");
              if (c == draw(s, recording(number, text, 42, 0), -1, 0)) wrong("the list row ignores the sound");
            }
            continue;
          }
          const gfx::Canvas quiet = draw(s, recording(number, text, state == 4 ? 5025 : 42, 0), state == 3 ? 0 : -1, state == 3 ? number : 0);
          if (!(c == quiet)) wrong("an unprocessed waveform replaced the Hero picture");
          if (!(c == draw(s, n, state == 3 ? 0 : -1, state == 3 ? number : 0))) wrong("the same recording looks different the second time");
        }
  });
  printf("  %d pages, %d problems\n", pages, bad);
  CHECK_EQ(bad, 0);
}

TEST(processing_keeps_the_picture_steady_and_shows_a_progress_mark_by_the_age) {
  for (const auto layout : {model::Home::List, model::Home::Hero}) {
    model::Settings s = kit::plain();
    s.home = layout;
    s.navigation = model::Navigation::Left;
    ui::Context ctx;
    ctx.settings = s;
    ui::Home home;
    home.total = 5;
    model::Note sample;
    sample.number = 17;
    sample.text = model::TextState::None;
    for (int i = 0; i < model::kWaveBars; i++) sample.wave[i] = uint8_t(7 + i % 8);
    home.notes = {sample};
    const auto render = [&] {
      gfx::Canvas canvas;
      seen.clear(), gfx::Canvas::observer = note;
      ui::draw(canvas, ctx, {}, home);
      gfx::Canvas::observer = nullptr;
      return canvas;
    };
    const auto idle = render();
    home.busyNote = home.processingNote = sample.number;
    home.busy = ui::S::Transcribing;
    const auto transcribing = render();
    const auto m = ui::metrics(s);
    const int ageLeft = m.textEnd - text::width("#17", *m.body);
    const auto checkMark = [&](const gfx::Canvas& processing, const gfx::Canvas& before) {
      int markPixels = 0, otherPixels = 0;
      const auto age = std::find_if(seen.begin(), seen.end(), [](const Text& t) { return t.is == "#17"; });
      CHECK(age != seen.end());
      if (age == seen.end()) return;
      for (int y = 0; y < 200; y++)
        for (int x = 0; x < 200; x++)
          if (processing.black(x, y) != before.black(x, y)) {
            if (layout == model::Home::List && x >= ageLeft && x < m.textEnd) {
              if (y >= age->baseline + 5) markPixels++;
            } else if (layout == model::Home::Hero && x >= ageLeft - 6 && x < ageLeft) {
              markPixels++;
            } else {
              otherPixels++;
            }
          }
      CHECK(markPixels > 0);
      CHECK(markPixels <= 99);
      CHECK_EQ(otherPixels, 0);
    };
    checkMark(transcribing, idle);

    home.notes.front().text = model::TextState::Done;
    home.notes.front().title = "Garden plan";
    home.busy = ui::S::Summarizing;
    home.summarizing = true;
    const auto summarizing = render();
    checkMark(summarizing, layout == model::Home::List ? idle : transcribing);
    CHECK(!(summarizing == transcribing));
    home.busyNote = home.processingNote = 0;
    CHECK(!(render() == summarizing));
  }
}

TEST(hero_topic_processing_uses_the_same_style_and_placement_as_the_result) {
  using model::Style, model::TopicText;
  const gfx::Rect area{34, 6, 159, 163};
  model::Insights topic;
  topic.title = topic.center = "Garden plans";
  std::vector<gfx::Canvas> styles;
  for (const Style style : {Style::Topography, Style::Halftone, Style::Constellation, Style::Dither, Style::Burst}) {
    gfx::Canvas pending, ready;
    ui::heroTopicPicture(pending, area, nullptr, 42, style, TopicText::Few, 27);
    ui::heroTopicPicture(ready, area, &topic, 42, style, TopicText::Off, 27);
    CHECK(!(pending == gfx::Canvas{}));
    CHECK(std::find(styles.begin(), styles.end(), pending) == styles.end());
    for (int y = 0; y < 200; y++)
      for (int x = 0; x < 200; x++)
        if (pending.black(x, y)) CHECK(ready.black(x, y));
    styles.push_back(pending);
  }
  gfx::Canvas automatic;
  ui::heroTopicPicture(automatic, area, nullptr, 42, Style::Auto, TopicText::Few, 27);
  const uint32_t choice = ui::mix(ui::mix(42u * 2654435761u + 17) + 0x9e3779b9u) % styles.size();
  CHECK(automatic == styles[choice]);
}

TEST(hero_labels_clear_the_recording_row) {
  using model::Navigation, model::Size, model::Style, model::TopicText;
  ui::HeroSleep sleep;
  sleep.visual.emplace();
  sleep.visual->insights.title = sleep.visual->insights.center = "Garden plans";
  sleep.visual->insights.branches = {"New shoots", "Water", "Seeds"};
  for (const auto nav : {Navigation::Top, Navigation::Left, Navigation::Right}) {
    for (const auto size : {Size::Medium, Size::Large}) {
      ui::Context ctx;
      ctx.settings.navigation = nav;
      ctx.settings.size = size;
      ctx.settings.topicText = TopicText::Few;
      const auto m = ui::metrics(ctx.settings);
      const int top = m.y0 + (m.top ? 26 - (14 - m.cap) / 2 : m.cap + 7) + 6;
      const int bottom = m.y1 - 17 - m.cap;
      for (const auto style : {Style::Topography, Style::Halftone, Style::Constellation, Style::Dither, Style::Burst}) {
        ctx.settings.style = style;
        for (const uint32_t seed : {1u, 42u, 103u}) {
          sleep.visual->seed = seed;
          gfx::Canvas picture, withoutLabels;
          sleep.hideTopicText = false;
          ui::draw(picture, ctx, {}, sleep);
          sleep.hideTopicText = true;
          ui::draw(withoutLabels, ctx, {}, sleep);
          CHECK(!(withoutLabels == picture));
          int changedOutside = 0;
          for (int y = 0; y < 200; y++)
            for (int x = 0; x < 200; x++)
              if (x < std::max(6, m.text) || x >= m.textEnd || y < top || y >= bottom)
                changedOutside += picture.black(x, y) != withoutLabels.black(x, y);
          CHECK_EQ(changedOutside, 0);
        }
      }
    }
  }
}

// The form follows the sound in every size: more ink where it was loud, whether large on Home or small in a row (D-44).
TEST(a_drawing_shows_the_dynamics_in_every_size) {
  constexpr gfx::Rect kSizes[] = {{30, 34, 160, 138}, {30, 34, 165, 54}, {4, 60, 188, 50}, {34, 60, 118, 21}, {34, 60, 118, 15}};
  for (const gfx::Rect r : kSizes)
    for (const uint32_t number : {40u, 41u, 42u, 43u}) {
      const auto ink = [&](auto&& loudness) {
        model::Note n;
        n.number = number;
        for (int i = 0; i < model::kWaveBars; i++) n.wave[i] = uint8_t(loudness(i));
        gfx::Canvas c;
        c.clear(), ui::sketch(c, r, n.wave, n.number, false);
        std::array<int, 3> thirds{};
        for (int y = 0; y < 200; y++)
          for (int x = 0; x < 200; x++) {
            if (!c.black(x, y)) continue;
            CHECK(x >= r.x && x < r.right() && y >= r.y && y < r.bottom());
            thirds[size_t((x - r.x) * 3 / r.w)]++;
          }
        return thirds;
      };
      const auto rising = ink([](int i) { return i * 15 / 47; }), fading = ink([](int i) { return 15 - i * 15 / 47; });
      const auto call = ink([](int i) { return i >= 20 && i < 28 ? 15 : 2; });
      CHECK(rising[2] * 2 > rising[0] * 3);
      CHECK(fading[0] * 2 > fading[2] * 3);
      CHECK(call[1] * 5 > call[0] * 6 && call[1] * 5 > call[2] * 6);
    }
}
TEST(switch_hints_show_the_button_and_fit_every_setup) {
  bad = pages = 0;
  everySetup([](model::Settings s) {
    const ui::Metrics m = ui::metrics(s);
    for (const ui::S hint : {ui::S::HoldSwitch, ui::S::HoldForHome, ui::S::DiskModeHint}) {
      const std::string_view words = ui::tr(hint, s.language);
      if (words.find(ui::kSwitch) == words.npos) wrong("the Switch button is named, not shown");
      if (ui::switchWidth(words, ui::hintFace(words, *m.body, m.textEnd - m.text)) > m.textEnd - m.text) wrong("too wide: " + std::string(words));
    }
  });
  CHECK_EQ(bad, 0);
}
