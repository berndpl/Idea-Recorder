// Commands over USB or the simulator's terminal. They press keys and read values; a release image has none of
// them, because the screen can show a note (spec 6.6).
#include <charconv>
#include <memory>

#include "app/application.h"
#include "core/model/insights_json.h"
#include "platform/build.h"

namespace app {

void Application::trace(int64_t edge, const std::string& what, int64_t took) {
  if (!platform::developmentBuild() || !perf_) return;
  board_.log("[PERF] +" + std::to_string(now() - edge) + " " + what + " " + std::to_string(took) + "ms");
}

#ifdef RECORDER_DEVELOPMENT

namespace {
std::string_view word(std::string_view& line) {
  while (!line.empty() && line.front() == ' ') line.remove_prefix(1);
  const std::string_view w = line.substr(0, line.find(' '));
  line.remove_prefix(w.size());
  return w;
}
}  // namespace

// Runs on the application's task, so that it sees a consistent state. The caller waits.
std::string Application::command(std::string_view line) {
  while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
  asked_ = true;
  if (line.substr(0, 6) == "IDEAS ") return cable(line);
  return answered([this, what = std::string(line)] { return obey(what); }, 10000, "ERR busy");
}

std::string Application::obey(std::string_view line) {
  const std::string_view what = word(line);
  if (what == "SCREEN?") {
    const auto glass = std::make_unique<gfx::Canvas>();   // 5 KB, too much for the stack of this task
    gfx::Canvas& c = *glass;
    screen_.copyGlass(c);
    static const char digits[] = "0123456789abcdef";
    std::string s = "SCREEN ";
    s.reserve(s.size() + size_t(gfx::kBytes) * 2);
    for (int i = 0; i < gfx::kBytes; i++) s += digits[c.data()[i] >> 4], s += digits[c.data()[i] & 15];
    return s;
  }
  if (what == "TAP") {
    const std::string_view button = word(line), hold = word(line);
    if (button != "select" && button != "switch") return "ERR button";
    int ms = 60;
    if (!hold.empty() && (std::from_chars(hold.data(), hold.data() + hold.size(), ms).ec != std::errc() || ms < 1 || ms > 60000)) return "ERR time";
    const bool lower = (button == "switch") != (s_.orientation == model::Orientation::Down);
    const int64_t t = now();
    injected_.push_back({lower, true, t}), injected_.push_back({lower, false, t + ms});
    std::stable_sort(injected_.begin(), injected_.end(), [](const auto& a, const auto& b) { return a.ms < b.ms; });
    return "OK";
  }
  if (what == "VIEW") return viewCommand(word(line));
  if (what == "PERF") return perf_ = word(line) == "1", "OK";
  if (what == "HEAP?") {
    static const char* const names[] = {"internal_free", "internal_largest", "internal_min", "dma_free", "dma_largest", "dma_min", "psram_free"};
    const platform::MemoryState m = board_.memory();
    std::string s = "[Heap]";
    for (int i = 0; i < 7; i++) s += std::string(" ") + names[i] + "=" + std::to_string(m.values[i]);
    return s;
  }
  if (what == "STORAGE?") {
    services::Usage u;
    if (!cardReady_ || !library_->usage(u)) return "[Storage] state=missing";
    return "[Storage] state=ready total=" + std::to_string(u.total) + " free=" + std::to_string(u.free) + " notes=" + std::to_string(library_->count());
  }
  if (what == "BATTERY?")
    return "[Battery] mv=" + std::to_string(battery_.millivolts()) + " percent=" + std::to_string(battery_.percent()) +
           " charging=" + (battery_.charging() ? "1" : "0") + " computer=" + (battery_.computer() ? "1" : "0") + " low=" + (battery_.low() ? "1" : "0");
  if (what == "STATUS?")
    return "[Status] version=" + std::string(platform::version()) + " place=" + std::to_string(int(place_)) + " sheet=" + std::to_string(int(sheet_)) + " position=" + std::to_string(position_) + " focus=" + std::to_string(focus_) +
           " page=" + std::to_string(page_) + " notes=" + std::to_string(total_) + " recording=" + (recording_ ? "1" : "0") + " held=" + (recording_ && held_ ? "1" : "0") + " moment=" + std::to_string(recording_ ? moment_ : 0) +
           " undo=" + (undo_.number ? "1" : "0") + " shots=" + std::to_string(shots_) + " volume=" + std::to_string(s_.volume) + " station=" + std::to_string(station()) +
           " wifi=" + (net_.up ? "1" : "0") + " ble=" + (net_.appLinked ? "1" : "0") + " online=" + (onlineBusy_ ? "1" : "0") +
           " problem=" + (problemWord() != ui::S::Count ? "1" : netProblem_ || onlineProblem_ ? "2" : "0") +
           " settled=" + (screen_.settled() ? "1" : "0") + " uptime=" + std::to_string(now()) + " wake=" + std::to_string(int(board_.power().wake())) + " layout=" + std::to_string(int(s_.navigation)) + " size=" + std::to_string(int(s_.size)) + " address=" + (net_.up ? board_.wifi().link().address : "-");
  if (what == "NOTES") return makeNotes(word(line));
  if (what == "HELP") return "NOTES <1 to 24> (only on an empty card)\nTAP select|switch [ms]\nVIEW record|note|notepage|actions|details|settings\nSCREEN?\nPERF 0|1\nHEAP?\nSTORAGE?\nBATTERY?\nSTATUS?";
  return "ERR unknown command";
}

// Invented notes for device checks. Never beside notes of a person: those are not ours to mix with.
std::string Application::makeNotes(std::string_view amount) {
  int n = 0;
  if (std::from_chars(amount.data(), amount.data() + amount.size(), n).ec != std::errc() || n < 1 || n > 24) return "ERR number";
  if (!cardReady_ || recording_ || total_) return "ERR the card is missing or holds notes";
  std::vector<int16_t> tone(16000);
  for (size_t i = 0; i < tone.size(); i++) tone[i] = int16_t(int(i % 40) * 100 - 2000);   // 400 Hz
  const int64_t t = utc();
  for (int i = n; i--;) {
    auto r = library_->record(t ? t - i * 7200 : 0);
    model::Note note;
    note.samples = 48000;
    for (int j = 0; j < model::kWaveBars; j++) note.wave[j] = uint8_t(j * 7 % 16);
    if (!r || !r->append(tone.data(), tone.size()) || !r->append(tone.data(), tone.size()) || !r->append(tone.data(), tone.size()) || !r->finish({}, note)) return "ERR cannot write";
    std::string text = "An invented note about the garden wall, number " + std::to_string(note.number) + ".";
    while (text.size() < 900) text += " The wall gets a door, and behind it there is a bench for two people.";
    model::Insights in;                              // with a topic picture, which bench.py opens
    in.title = in.center = "Garden wall " + std::to_string(note.number), in.topic = "An invented topic", in.branches = {"Door", "Bench"};
    in.takeaways = {"Keep it small"};
    if (!library_->writeText(note.number, services::Part::Text, text) || !library_->writeText(note.number, services::Part::Insights, model::toJson(in)) || !library_->find(note.number, note)) return "ERR cannot write";
    note.title = in.title, note.preview = text.substr(0, 150), note.category = "Idea", note.text = model::TextState::Done;
    if (!library_->update(note)) return "ERR cannot write";
  }
  return toHome(true), "OK";
}

std::string Application::viewCommand(std::string_view what) {
  if (recording_ || place_ == Place::NoCard || place_ == Place::Charge || place_ == Place::Unsupported || place_ == Place::Playing || place_ == Place::Radio) return "ERR state";
  if (place_ == Place::Connect) leaveConnect();
  clearNotice();
  lastPress_ = now();
  if (what == "settings") return openSheet(Sheet::Main), "OK";
  if (what == "record") return toHome(true), "OK";
  std::vector<model::Note> notes;
  if (!library_->list(0, 1, notes) || notes.empty()) return "ERR no note";
  toHome(true), position_ = 0;
  openNote(notes[0].number);
  if (what == "note") return "OK";                   // the first page: the topic picture, if there is one
  if (what == "notepage") {                          // the first page of text
    if (place_ == Place::Note && book_.picture() && book_.scroll.page(0, lines_)) page_ = 1;
    return "OK";
  }
  openMenu();
  return what == "actions" || what == "details" ? "OK" : "ERR view";
}

#else
std::string Application::command(std::string_view) { return {}; }
#endif

}  // namespace app
