#include "services/demo_library.h"

#include <algorithm>
#include <cstring>

#include "core/audio/wav.h"
#include "core/model/insights_json.h"

namespace services {

using model::Note;
using model::TextState;

namespace {
constexpr uint32_t kSecond = 16000;
constexpr char kMagic[] = "DEMO1";

void put(std::string& out, uint64_t v, int bytes) { for (int i = 0; i < bytes; i++) out += char(uint8_t(v >> (8 * i))); }
void put(std::string& out, std::string_view s) { put(out, s.size(), 4), out.append(s); }

// Reads what `put` wrote; once anything is missing, every later read fails too.
struct Cursor {
  std::string_view in;
  bool ok = true;
  uint64_t number(int bytes) {
    if (!ok || in.size() < size_t(bytes)) return ok = false, 0;
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++) v |= uint64_t(uint8_t(in[size_t(i)])) << (8 * i);
    in.remove_prefix(size_t(bytes));
    return v;
  }
  std::string text() {
    const size_t n = size_t(number(4));
    if (!ok || in.size() < n) return ok = false, std::string();
    std::string s(in.substr(0, n));
    in.remove_prefix(n);
    return s;
  }
};
}  // namespace

// ---- Readers ----------------------------------------------------------------------

class DemoLibrary::Open final : public Reader {
 public:
  // `tape` is read where it holds the sound; beyond it, and for other notes, the sound is silence.
  Open(DemoLibrary& l, uint32_t number, std::string text, const int16_t* tape, uint32_t tapeSamples, uint32_t samples, bool sound)
      : l_(l), number_(number), text_(std::move(text)), tape_(tape), tapeSamples_(tapeSamples), sound_(sound) {
    if (sound_) {
      const auto head = audio::wavHeader(samples);
      text_.assign(reinterpret_cast<const char*>(head.data()), head.size());
      size_ = uint32_t(head.size()) + samples * 2;
    } else {
      size_ = uint32_t(text_.size());
    }
  }
  ~Open() override {
    platform::Lock hold(*l_.lock_);
    if (const auto at = l_.notes_.find(number_); at != l_.notes_.end()) at->second.readers--;
  }
  uint32_t size() const override { return size_; }
  bool seek(uint32_t offset) override { return offset <= size_ && (at_ = offset, true); }
  int read(void* data, size_t n) override {
    n = std::min<size_t>(n, size_ - at_);
    auto* out = static_cast<uint8_t*>(data);
    for (size_t i = 0; i < n; i++, at_++) {
      if (at_ < text_.size()) { out[i] = uint8_t(text_[at_]); continue; }
      const uint32_t sample = (at_ - uint32_t(text_.size())) / 2;
      const uint16_t v = tape_ && sample < tapeSamples_ ? uint16_t(tape_[sample]) : 0;
      out[i] = uint8_t(at_ % 2 == 0 ? v & 255 : v >> 8);   // the header is even, so the samples start even
    }
    return int(n);
  }

 private:
  DemoLibrary& l_;
  const uint32_t number_;
  std::string text_;
  const int16_t* tape_;
  const uint32_t tapeSamples_;
  const bool sound_;
  uint32_t size_ = 0, at_ = 0;
};

class DemoLibrary::Tape final : public Recording {
 public:
  Tape(DemoLibrary& l, uint32_t number, int64_t created) : l_(l), number_(number), created_(created) {}
  ~Tape() override { if (!over_) discard(); }
  uint32_t number() const override { return number_; }
  bool append(const int16_t* samples, size_t count) override {
    if (over_) return false;
    if (l_.tape_ && samples_ < kTapeSamples) std::memcpy(l_.tape_ + samples_, samples, std::min<size_t>(count, kTapeSamples - samples_) * 2);
    samples_ += uint32_t(count);
    return true;
  }
  bool checkpoint() override { return !over_; }
  uint64_t freeBytes() override { return uint64_t(1) << 34; }
  bool finish(const std::vector<uint32_t>& momentsMs, Note& note) override {
    if (over_) return false;
    std::string moments;
    for (uint32_t m : momentsMs) moments += (moments.empty() ? "" : ",") + std::to_string(m);
    return kept(keep(note, moments));
  }
  bool finishFailed(Note& note) override { return !over_ && kept(keep(note, {})); }
  bool discard() override {
    if (over_) return false;
    over_ = true;
    platform::Lock hold(*l_.lock_);
    l_.recording_ = false, l_.tapeNote_ = 0;
    return true;
  }

 private:
  bool kept(bool ok) {
    if (ok) l_.saveTape(), l_.save();
    return ok;
  }
  bool keep(Note& note, const std::string& moments) {
    over_ = true;
    platform::Lock hold(*l_.lock_);
    l_.recording_ = false;
    if (!l_.demo_) return false;                     // Demo ended meanwhile: nothing to keep it in
    Entry e;
    Note& n = e.note;
    n.number = number_, n.created = created_, n.samples = samples_, n.audioBytes = uint32_t(audio::kWavHeader) + samples_ * 2;
    std::copy(std::begin(note.wave), std::end(note.wave), n.wave);
    if (!moments.empty()) e.parts[int(Part::Moments)] = moments, n.moments = true;
    l_.tapeNote_ = number_, l_.tapeSamples_ = std::min(samples_, kTapeSamples);
    l_.notes_[number_] = std::move(e), l_.revision_++;
    note = n;
    return true;
  }
  DemoLibrary& l_;
  const uint32_t number_;
  const int64_t created_;
  uint32_t samples_ = 0;
  bool over_ = false;
};

// ---- The library ------------------------------------------------------------------

DemoLibrary::DemoLibrary(platform::Board& board, Library& card) : board_(board), card_(card), lock_(board.tasks().mutex()) {}
DemoLibrary::~DemoLibrary() = default;

void DemoLibrary::setDemo(bool on, int64_t nowUtc) {
  {
    platform::Lock hold(*lock_);
    if (on && demo_) return;                         // off again still empties what was kept
    notes_.clear(), tapeNote_ = 0, tapeSamples_ = 0, revision_++;
    if (on) invent(nowUtc);
    demo_ = on;
  }
  save(), saveTape();                                // a new Demo starts as invented; off leaves nothing behind
}

void DemoLibrary::resume(int64_t nowUtc) {
  std::string kept, sound;
  const bool known = card_.loadBlob(kNotesFile, kept, 1 << 20) && !kept.empty();
  if (known) card_.loadBlob(kTapeFile, sound, kTapeSamples * 2);
  {
    platform::Lock hold(*lock_);
    if (demo_) return;
    notes_.clear(), tapeNote_ = 0, tapeSamples_ = 0, revision_++;
    if (!known || !unpack(kept)) notes_.clear(), tapeNote_ = 0, invent(nowUtc);
    else if (tapeNote_ && notes_.count(tapeNote_) && !sound.empty()) {
      if (!tape_) tape_ = static_cast<int16_t*>(board_.allocate(kTapeSamples * 2));
      tapeSamples_ = std::min<uint32_t>(uint32_t(sound.size() / 2), kTapeSamples);
      if (tape_) std::memcpy(tape_, sound.data(), tapeSamples_ * 2);
      else tapeNote_ = 0;
    } else tapeNote_ = 0;
    demo_ = true;
  }
}

std::string DemoLibrary::pack() const {
  std::string out(kMagic);
  put(out, tapeNote_, 4), put(out, notes_.size(), 4);
  for (const auto& [number, e] : notes_) {
    const Note& n = e.note;
    put(out, n.number, 4), put(out, uint64_t(n.created), 8), put(out, n.samples, 4), put(out, n.audioBytes, 4);
    put(out, uint8_t(n.text), 1), put(out, n.insights | n.formatted << 1 | n.compact << 2 | n.moments << 3 | e.hidden << 4, 1);
    put(out, n.attempts, 1), put(out, uint64_t(n.retryAt), 8), put(out, n.formattedCost, 4), put(out, uint8_t(n.translation), 1);
    out.append(reinterpret_cast<const char*>(n.wave), sizeof n.wave);
    put(out, n.language), put(out, n.title), put(out, n.category), put(out, n.preview);
    for (const std::string& part : e.parts) put(out, part);
  }
  return out;
}

bool DemoLibrary::unpack(std::string_view data) {
  const std::string_view magic(kMagic);
  if (data.substr(0, magic.size()) != magic) return false;
  Cursor c{data.substr(magic.size())};
  tapeNote_ = uint32_t(c.number(4));
  const uint32_t count = uint32_t(c.number(4));
  for (uint32_t i = 0; i < count && c.ok; i++) {
    Entry e;
    Note& n = e.note;
    n.number = uint32_t(c.number(4)), n.created = int64_t(c.number(8)), n.samples = uint32_t(c.number(4)), n.audioBytes = uint32_t(c.number(4));
    n.text = model::TextState(c.number(1));
    const uint64_t flags = c.number(1);
    n.insights = flags & 1, n.formatted = flags & 2, n.compact = flags & 4, n.moments = flags & 8, e.hidden = flags & 16;
    n.attempts = uint8_t(c.number(1)), n.retryAt = int64_t(c.number(8)), n.formattedCost = uint32_t(c.number(4));
    n.translation = model::Translation(c.number(1));
    for (uint8_t& bar : n.wave) bar = uint8_t(c.number(1));
    n.language = c.text(), n.title = c.text(), n.category = c.text(), n.preview = c.text();
    for (std::string& part : e.parts) part = c.text();
    if (c.ok) notes_[n.number] = std::move(e);
  }
  return c.ok && c.in.empty();
}

void DemoLibrary::save() {
  std::string data;
  {
    platform::Lock hold(*lock_);
    if (demo_) data = pack();
  }
  card_.saveBlob(kNotesFile, data);
}

void DemoLibrary::saveTape() {
  uint32_t samples;
  {
    platform::Lock hold(*lock_);
    samples = demo_ && tape_ && tapeNote_ ? tapeSamples_ : 0;
  }
  card_.saveBlob(kTapeFile, std::string_view(reinterpret_cast<const char*>(tape_), samples * 2));
}

uint32_t DemoLibrary::count() {
  if (!demo_) return card_.count();
  platform::Lock hold(*lock_);
  return uint32_t(order().size());
}
// Apart from the card's, so that every switch is a change for whoever watches the list.
uint32_t DemoLibrary::revision() {
  if (!demo_) return card_.revision();
  platform::Lock hold(*lock_);
  return 0x80000000u | revision_;
}
bool DemoLibrary::list(uint32_t from, uint32_t count, std::vector<Note>& out) {
  if (!demo_) return card_.list(from, count, out);
  platform::Lock hold(*lock_);
  const auto all = order();
  for (size_t i = from; i < all.size() && i < size_t(from) + count; i++) out.push_back(notes_.at(all[i]).note);
  return true;
}
bool DemoLibrary::find(uint32_t number, Note& out, uint32_t* position) {
  if (!demo_) return card_.find(number, out, position);
  platform::Lock hold(*lock_);
  const auto all = order();
  const auto at = std::find(all.begin(), all.end(), number);
  if (at == all.end()) return false;
  if (position) *position = uint32_t(at - all.begin());
  return out = notes_.at(number).note, true;
}

std::unique_ptr<Recording> DemoLibrary::record(int64_t createdUtc) {
  if (!demo_) return card_.record(createdUtc);
  platform::Lock hold(*lock_);
  if (recording_) return nullptr;
  if (tapeNote_ && notes_.count(tapeNote_) && notes_.at(tapeNote_).readers) return nullptr;   // its sound is being played
  if (!tape_) tape_ = static_cast<int16_t*>(board_.allocate(kTapeSamples * 2));   // without it, silence
  const uint32_t number = notes_.empty() ? kFirst : notes_.rbegin()->first + 1;
  recording_ = true, tapeNote_ = 0;
  return std::make_unique<Tape>(*this, number, createdUtc);
}
bool DemoLibrary::enoughSpace() { return demo_ || card_.enoughSpace(); }

std::unique_ptr<Reader> DemoLibrary::read(uint32_t number, Part part) {
  if (!demo_) return card_.read(number, part);
  platform::Lock hold(*lock_);
  const auto at = notes_.find(number);
  if (at == notes_.end()) return nullptr;
  Entry& e = at->second;
  const bool sound = part == Part::Audio;
  if (!sound && e.parts[int(part)].empty()) return nullptr;
  const bool taped = sound && number == tapeNote_;
  e.readers++;
  return std::make_unique<Open>(*this, number, sound ? std::string() : e.parts[int(part)], taped ? tape_ : nullptr,
                                taped ? tapeSamples_ : 0, e.note.samples, sound);
}
bool DemoLibrary::readText(uint32_t number, Part part, std::string& out, size_t limit) {
  if (!demo_) return card_.readText(number, part, out, limit);
  platform::Lock hold(*lock_);
  const auto at = notes_.find(number);
  if (at == notes_.end() || part == Part::Audio) return false;
  const std::string& s = at->second.parts[int(part)];
  return !s.empty() && s.size() <= limit && (out = s, true);
}
bool DemoLibrary::writeText(uint32_t number, Part part, std::string_view text) {
  if (!demo_) return card_.writeText(number, part, text);
  {
    platform::Lock hold(*lock_);
    const auto at = notes_.find(number);
    if (at == notes_.end() || part == Part::Audio) return false;
    at->second.parts[int(part)] = std::string(text), revision_++;
  }
  return save(), true;
}
std::unique_ptr<Writer> DemoLibrary::writeCompact(uint32_t number) { return demo_ ? nullptr : card_.writeCompact(number); }
bool DemoLibrary::update(const Note& note) {
  if (!demo_) return card_.update(note);
  {
    platform::Lock hold(*lock_);
    const auto at = notes_.find(note.number);
    if (at == notes_.end()) return false;
    at->second.note = note, revision_++;
  }
  return save(), true;
}
bool DemoLibrary::hide(uint32_t number, bool hidden) {
  if (!demo_) return card_.hide(number, hidden);
  {
    platform::Lock hold(*lock_);
    const auto at = notes_.find(number);
    if (at == notes_.end()) return false;
    at->second.hidden = hidden, revision_++;
  }
  return save(), true;
}
Removal DemoLibrary::remove(uint32_t number, const int64_t* createdUtc) {
  if (!demo_) return card_.remove(number, createdUtc);
  {
    platform::Lock hold(*lock_);
    const auto at = notes_.find(number);
    if (at == notes_.end()) return Removal::NotFound;
    if (createdUtc && *createdUtc != at->second.note.created) return Removal::Changed;
    if (at->second.readers) return Removal::Busy;
    if (number == tapeNote_) tapeNote_ = 0;
    notes_.erase(at), revision_++;
  }
  return save(), Removal::Done;
}
Removal DemoLibrary::removeAll(uint32_t last) {
  if (!demo_) return card_.removeAll(last);
  {
    platform::Lock hold(*lock_);
    for (auto at = notes_.begin(); at != notes_.end();) {
      if (at->first <= last && !at->second.readers) at = notes_.erase(at);
      else ++at;
    }
    if (!notes_.count(tapeNote_)) tapeNote_ = 0;
    revision_++;
  }
  return save(), Removal::Done;
}
bool DemoLibrary::eraseEverything() { return !demo_ && card_.eraseEverything(); }

std::vector<uint32_t> DemoLibrary::order() const {
  std::vector<uint32_t> out;
  for (auto at = notes_.rbegin(); at != notes_.rend(); ++at) if (!at->second.hidden) out.push_back(at->first);
  return out;
}

// ---- The invented notes -------------------------------------------------------------

void DemoLibrary::invent(int64_t now) {
  struct Made {
    const char* title;                              // empty: not processed (yet)
    int minutesAgo, seconds;
    TextState state;
    const char* category;
    const char* text;
    std::vector<std::string> branches, takeaways;
    const char* topic;
    const char* center;
  };
  static const Made made[] = {
      {"Shelf from old crates", 3 * 24 * 60, 48, TextState::Done, "idea",
       "What if the old fruit crates became a shelf? Stack three of them, sand the edges, and leave the labels on, "
       "because they are the nice part. Two screws between each crate should be enough.",
       {"Crates", "Sanding", "Labels"}, {"Keep the labels visible", "Two screws per joint"}, "Furniture", "Crate shelf"},
      {"Bike light repair", 2 * 24 * 60 + 300, 31, TextState::Done, "tasks",
       "The rear light on the bike flickers again. Probably the cable at the rack. Buy a new cable tie and some tape, "
       "and check it on Saturday morning before the ride.",
       {"Cable", "Rack", "Saturday"}, {"Check the cable at the rack"}, "Repairs", "Bike light"},
      {"", 2 * 24 * 60, 5, TextState::NoSpeech, "", "", {}, {}, "", ""},
      {"Picnic by the river", 26 * 60, 57, TextState::Done, "meeting",
       "Invite the neighbours to a picnic by the river next Sunday. Everyone brings one dish. We need a big blanket, "
       "lemonade and something for shade. Ask who has a folding table.",
       {"Food", "Shade", "Guests"}, {"Everyone brings one dish", "Ask about a folding table"}, "Weekend", "River picnic"},
      {"Morning walk loop", 20 * 60, 64, TextState::Done, "idea",
       "A better morning walk: down to the bakery, along the canal, back over the small bridge. It is about thirty "
       "minutes. The light on the water is best just after seven.",
       {"Bakery", "Canal", "Bridge"}, {"Start just after seven", "Thirty minutes is enough"}, "Habits", "Morning walk"},
      {"Herbs for the balcony", 5 * 60, 22, TextState::Done, "groceries",
       "Buy basil, mint and chives for the balcony box, and a bag of soil. The box gets sun until noon.",
       {"Basil", "Mint", "Chives"}, {"Sun until noon"}, "Garden", "Balcony herbs"},
      {"", 90, 41, TextState::Waiting, "", "", {}, {}, "", ""},
      {"", 12, 18, TextState::None, "", "", {}, {}, "", ""},
  };
  uint32_t number = kFirst;
  for (const Made& m : made) {
    Entry e;
    Note& n = e.note;
    n.number = number++;
    n.created = now ? now - int64_t(m.minutesAgo) * 60 : 0;
    n.samples = uint32_t(m.seconds) * kSecond;
    n.audioBytes = uint32_t(audio::kWavHeader) + n.samples * 2;
    n.text = m.state;
    for (int i = 0; i < model::kWaveBars; i++)                // a voice: louder in the middle, with pauses
      n.wave[i] = uint8_t(i % 11 == 10 ? 1 : 4 + (int(n.number) * 7 + i * 5) % 9 + (i > 12 && i < 36 ? 2 : 0));
    if (m.state == TextState::Done) {
      model::Insights in;
      in.title = m.title, in.topic = m.topic, in.center = m.center, in.branches = m.branches, in.takeaways = m.takeaways;
      in.language = "en", in.madeBy = "demo";
      model::Actions a;
      a.category = m.category;
      if (a.category == "tasks") a.tasks = {{"Buy a cable tie", "Saturday"}, {"Check the rear light", ""}};
      if (a.category == "groceries") a.groceries = {{"Basil", ""}, {"Mint", ""}, {"Chives", ""}, {"Soil", "one bag"}};
      if (a.category == "meeting") a.meeting = model::Meeting{"River picnic", "Sunday", {"Neighbours"}, {"Dishes", "Shade"}, {"Who has a folding table?"}};
      in.actions = a;
      in.reflection = model::Reflection{"You are turning something small into a plan.", "Small plans get done.",
                                        "What is the first step you could take today?", "classic", "demo", {"Write the first step down"}, std::nullopt};
      e.parts[int(Part::Text)] = m.text;
      e.parts[int(Part::Formatted)] = std::string("# ") + m.title + "\n\n" + m.text + "\n";
      e.parts[int(Part::Insights)] = model::toJson(in);
      n.insights = n.formatted = true;
      n.title = m.title, n.category = m.category, n.language = "en";
      n.preview = std::string(m.text).substr(0, 150);
    }
    notes_[n.number] = std::move(e);
  }
}

}  // namespace services
