// The note library on a simulated card. Names start with the acceptance criterion they belong to.
#include <algorithm>
#include <cstring>
#include <set>
#include <thread>

#include "core/audio/wav.h"
#include "tests/check.h"
#include "tests/support/cuts.h"

using namespace cardtest;
using model::Note;
using services::CardState;
using services::Part;
using services::Removal;

namespace {
constexpr const char* kData = "/RECORDER/DATA/";
struct Rig {
  explicit Rig(sim::Image i, bool open = true) : b(std::move(i)), l(services::makeLibrary(b)) { if (open) CHECK_EQ(l->open(), CardState::Ready); }
  CardState again() { l->close(); return l->open(); }
  // A finished note of `seconds`; its number, or 0.
  uint32_t note(double seconds = 0.2, const std::vector<uint32_t>& moments = {}) {
    auto r = l->record(b.now);
    if (!r) return 0;
    std::vector<int16_t> s(size_t(seconds * 16000));
    for (size_t i = 0; i < s.size(); i++) s[i] = soundAt(uint32_t(i));
    Note n;
    return r->append(s.data(), s.size()) && r->finish(moments, n) ? n.number : 0;
  }
  Board b;
  std::unique_ptr<services::Library> l;
};
std::string soundOf(services::Library& l, uint32_t n) {
  auto r = l.read(n, Part::Audio);
  std::string s(r ? r->size() : 0, 0);
  if (r && r->read(s.data(), s.size()) != int(s.size())) s = "unreadable";
  return s;
}
bool plays(services::Library& l, uint32_t n, size_t samples) {
  std::vector<int16_t> s;
  if (!wavSamples(soundOf(l, n), s) || s.size() != samples) return false;
  for (size_t i = 0; i < s.size(); i++) if (s[i] != soundAt(uint32_t(i))) return false;
  return true;
}
void healthy(const sim::Image& i, uint32_t lost = 0) {
  const Report r = examine(i);
  for (const auto& e : r.errors) std::printf("  card: %s\n", e.c_str());
  CHECK(r.errors.empty());
  CHECK_EQ(r.lost, lost);
  CHECK_EQ(r.excess, 0u);
  CHECK(r.fatsEqual);
}
// A small card with `bytes` free, to the next lower cluster.
sim::Image nearlyFull(uint64_t bytes) {
  sim::Image i = cardWithNotes(1, {.megabytes = 48, .sectorsPerCluster = 1});
  const uint64_t free = uint64_t(examine(i).free) * 512;
  addFile(i, "/FILLER/big.bin", std::string(size_t(free - bytes - 1024), 'f'));   // 1024: the new folder, and the root may grow
  const uint64_t now = uint64_t(examine(i).free) * 512;
  if (now > bytes) addFile(i, "/FILLER/rest.bin", std::string(size_t(now - bytes), 'f'));
  return i;
}
}  // namespace

TEST(USB_disk_handoff_waits_for_an_open_reader_and_prevents_reattaching) {
  Rig r(sim::formatFat32());
  const auto number = r.note();
  CHECK(number > 0);
  auto reader = r.l->read(number, Part::Audio);
  CHECK(reader != nullptr);
  CHECK(!r.l->closeForDiskMode());
  CHECK_EQ(r.l->state(), CardState::Ready);
  reader.reset();
  CHECK(r.l->closeForDiskMode());
  CHECK_EQ(r.l->open(), CardState::Missing);
  CHECK(!r.l->record(r.b.now));
}

// ---- Recording ------------------------------------------------------------------------------
TEST(AC_REC_7_space_needed_to_start) {
  for (uint64_t kb : {9000u, 9990u, 10000u, 11000u}) {
    Rig r(nearlyFull(kb * 1000 / 512 * 512 + (kb == 10000 ? 512 : 0)));
    const uint64_t free = uint64_t(examine(r.b.disk.image).free) * 512;
    CHECK(free >= kb * 1000 - 1024 && free <= kb * 1000 + 1024);
    CHECK_EQ(r.l->enoughSpace(), kb >= 10000);
    const uint64_t writes = r.b.disk.writes;
    auto tape = r.l->record(r.b.now);
    CHECK_EQ(tape != nullptr, kb >= 10000);
    if (kb < 10000) CHECK_EQ(r.b.disk.writes, writes);
  }
}
TEST(AC_REC_7_free_space_is_told_while_recording_and_a_full_card_keeps_the_note) {
  Rig r(nearlyFull(10200000));
  auto tape = r.l->record(r.b.now);
  CHECK(tape != nullptr);
  if (!tape) return;
  std::vector<int16_t> s(16000);
  uint32_t at = 0, told2mb = 0;
  int looks = 0;
  bool ok = true;
  while (ok && at < 16000 * 400) {
    for (int16_t& v : s) v = soundAt(at++);
    const uint64_t before = r.b.disk.reads;
    if (tape->freeBytes() < 2000000 && !told2mb) told2mb = at;
    looks += r.b.disk.reads != before;
    ok = tape->append(s.data(), s.size());
  }
  CHECK(!ok);                                          // nobody stopped it: the card is full
  CHECK(told2mb > 0 && told2mb < at);
  CHECK(looks <= 2);                                   // all other answers read nothing
  Note n;
  CHECK(tape->finishFailed(n));
  CHECK(n.samples > 16000 * 300 && n.samples + 5 * 16000 >= at);
  CHECK(plays(*r.l, n.number, n.samples));
  tape.reset();
  healthy(r.b.disk.image);
  CHECK_EQ(r.again(), CardState::Ready);
  CHECK(plays(*r.l, n.number, n.samples));
  CHECK_EQ(r.l->remove(n.number), Removal::Done);      // a full card can be emptied
  CHECK(r.l->enoughSpace());
  healthy(r.b.disk.image);
}
TEST(AC_REC_10_an_error_in_the_middle_keeps_what_was_recorded) {
  for (int kind = 0; kind < 3; kind++) {
    Rig r(cardWithNotes(2));
    auto tape = r.l->record(r.b.now);
    std::vector<int16_t> s(16000);
    uint32_t at = 0;
    const auto feed = [&](int seconds) {
      bool ok = true;
      for (int k = 0; ok && k < seconds; k++) {
        for (int16_t& v : s) v = soundAt(at++);
        ok = tape->append(s.data(), s.size());
      }
      return ok;
    };
    CHECK(feed(13));
    Note n;
    const uint32_t number = tape->number();
    if (kind == 0) {                                     // the card refuses, then works again
      r.b.disk.writeErrors = true;
      CHECK(!feed(2));
      r.b.disk.writeErrors = false;
      CHECK(tape->finishFailed(n));
    } else if (kind == 1) {                              // the microphone fails: everything so far is kept
      CHECK(tape->finishFailed(n));
      CHECK_EQ(n.samples, 13u * 16000);
    } else {                                             // the card is pulled out, and comes back
      r.b.disk.present = false;
      CHECK(!feed(2));
      CHECK(!tape->finishFailed(n));
      CHECK_EQ(r.l->state(), CardState::Missing);
      CHECK_EQ(r.l->count(), 0u);
      tape.reset();
      r.b.disk.present = true;
      CHECK_EQ(r.l->open(), CardState::Ready);
      CHECK(r.l->find(number, n));
    }
    CHECK_EQ(r.l->count(), 3u);
    CHECK_EQ(n.number, number);
    CHECK(n.samples >= 8 * 16000);
    CHECK(plays(*r.l, number, n.samples));
    std::string t;
    CHECK(!r.l->readText(number, Part::Moments, t));
    tape.reset();
    healthy(r.b.disk.image);
    CHECK(r.note() == number + 1);
  }
}
TEST(AC_REC_12_no_number_is_used_twice) {
  Rig r(sim::formatFat32());
  for (uint32_t n = 1; n <= 3; n++) CHECK_EQ(r.note(), n);
  CHECK_EQ(r.l->remove(3), Removal::Done);
  CHECK_EQ(r.again(), CardState::Ready);
  CHECK_EQ(r.note(), 4u);
  CHECK_EQ(r.l->removeAll(), Removal::Done);
  CHECK_EQ(r.l->count(), 0u);
  CHECK_EQ(r.again(), CardState::Ready);
  CHECK_EQ(r.note(), 5u);
  { auto tape = r.l->record(r.b.now); CHECK(tape && tape->number() == 6 && tape->discard()); }
  CHECK_EQ(r.note(), 7u);
  // Even with the counters gone, the files say which numbers were used.
  r.l->close();
  for (const char* f : {"STATE1.DAT", "STATE2.DAT", "ALIVE.DAT"}) CHECK(removeFile(r.b.disk.image, std::string(kData) + f));
  CHECK_EQ(r.l->open(), CardState::Ready);
  CHECK_EQ(r.note(), 8u);
  CHECK(r.l->eraseEverything());
  CHECK_EQ(r.note(), 1u);
  healthy(r.b.disk.image);
}
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define COUNT_HEAP
#endif
#endif
#ifdef COUNT_HEAP
extern "C" int __sanitizer_install_malloc_and_free_hooks(void (*)(const volatile void*, size_t), void (*)(const volatile void*));
static sim::Card* watched = nullptr;
static uint64_t heapUses = 0;
static void onMalloc(const volatile void*, size_t) { if (watched && !watched->busy) heapUses++; }
static void onFree(const volatile void*) {}
TEST(REC_the_heap_is_not_used_while_sound_is_added) {
  __sanitizer_install_malloc_and_free_hooks(onMalloc, onFree);
  Rig r(cardWithNotes(1));
  auto tape = r.l->record(r.b.now);
  std::vector<int16_t> s(1600, 5);
  watched = &r.b.disk;
  auto* proof = new std::vector<int>(1000);            // the counter works
  const uint64_t before = heapUses;
  delete proof;
  bool ok = true;
  for (int i = 0; i < 600; i++) ok = tape->append(s.data(), s.size()) && tape->freeBytes() && (i % 40 || tape->checkpoint()) && ok;
  const uint64_t used = heapUses - before;
  watched = nullptr;
  CHECK(ok);
  CHECK(before >= 1);
  CHECK_EQ(used, 0u);
}
#endif
TEST(REC_the_free_space_of_a_large_unknown_card_is_scanned_at_most_once) {
  // 64 GB, a FAT of 16,384 sectors, and a computer that states a wrong number.
  for (uint32_t stated : {5u, 1000000u}) for (uint32_t left : {200u, 400u}) {   // 32 KB each: 6.5 and 13 MB
    sim::Image i = cardWithNotes(1, {.megabytes = 65536});
    occupy(i, left, stated);
    Rig r(i);
    const uint64_t start = r.b.disk.reads;
    CHECK_EQ(r.l->enoughSpace(), left == 400);
    const uint64_t once = r.b.disk.reads - start, calls = r.b.disk.readCalls;
    CHECK(once <= 16500);
    CHECK_EQ(r.l->enoughSpace(), left == 400);
    if (left == 200) { CHECK_EQ(r.b.disk.reads - start, once); continue; }
    CHECK(r.b.disk.readCalls - calls < 20);
    auto tape = r.l->record(r.b.now);
    CHECK(tape != nullptr);
    if (!tape) return;
    std::vector<int16_t> s(16000, 5);
    int long_ = 0;
    uint64_t told = 0;
    const uint64_t recording = r.b.disk.reads;
    for (int k = 0; k < 330; k++) {                    // 10.5 MB
      CHECK(tape->append(s.data(), s.size()));
      const uint64_t before = r.b.disk.reads;
      told = tape->freeBytes();
      long_ += r.b.disk.reads - before > 200;
      const uint64_t truth = uint64_t(left) * 32768 - uint64_t(k + 1) * 32000;
      CHECK(told <= std::max<uint64_t>(truth + 200000, 4000000) || stated > 1000);
      if (told < 4000000) CHECK(told + 300000 > truth && told < truth + 300000);
    }
    CHECK(told < 4000000);                             // the recorder can end in time
    CHECK(long_ <= 1);
    CHECK(r.b.disk.reads - recording < 40000);
    CHECK(tape->discard());
  }
}
TEST(REC_nothing_is_allocated_and_little_is_written_while_recording) {
  Rig r(cardWithNotes(1));
  auto tape = r.l->record(r.b.now);
  std::vector<int16_t> s(1600, 5);
  const uint64_t writes = r.b.disk.writes;
  const size_t allocated = r.b.allocated;
  for (int i = 0; i < 600; i++) CHECK(tape->append(s.data(), s.size()));   // a minute
  CHECK_EQ(r.b.allocated, allocated);
  const uint64_t sound = 60 * 32000 / 512;
  CHECK(r.b.disk.writes - writes < sound + sound / 8);
  CHECK(tape->discard());
  tape.reset();
  CHECK_EQ(r.l->count(), 1u);
  healthy(r.b.disk.image);
}
TEST(REC_the_file_is_a_wav_for_the_player_and_keeps_its_date) {
  Rig r(cardWithNotes(0));
  const uint32_t n = r.note(3.3);
  const std::string f = soundOf(*r.l, n);
  const auto w = audio::parseWav(uint32_t(f.size()), [&](uint32_t at, void* to, size_t size) {
    return at + size <= f.size() && std::memcpy(to, f.data() + at, size);
  });
  CHECK(w && w->samples == 52800 && w->offset % 512 == 0);
  Note row;
  CHECK(r.l->find(n, row));
  CHECK_EQ(row.samples, 52800u);
  CHECK_EQ(row.created, r.b.now);
  CHECK(*std::max_element(std::begin(row.wave), std::end(row.wave)) == 15);
}
TEST(REQ_MOM_2_moments_are_a_nicety) {
  Rig r(cardWithNotes(0));
  const uint32_t n = r.note(3, {1000, 2000});
  std::string t;
  CHECK(r.l->readText(n, Part::Moments, t));
  CHECK_EQ(t, "1000,2000");
  Note with;
  CHECK(r.l->find(n, with) && with.moments);
  CHECK_EQ(r.l->remove(n), Removal::Done);
  for (const auto& f : examine(r.b.disk.image).files) CHECK(f.first.find(".MOM") == f.first.npos);
  // A place where only the Moments cannot be written: the sound is saved all the same.
  auto tape = r.l->record(r.b.now);
  std::vector<int16_t> s(32000, 9);
  CHECK(tape->append(s.data(), s.size()) && tape->checkpoint());
  uint32_t last = 0;
  for (const auto& f : examine(r.b.disk.image).files) for (uint32_t c : f.second.clusters) last = std::max(last, c);
  // The Moments go to the first free cluster behind the sound, which is data sector 2080 + 2 FATs onwards.
  const uint32_t reserved = 2048 + 32;
  const uint8_t* boot = r.b.disk.image.at(2048);
  const uint32_t fat = uint32_t(boot[36] | boot[37] << 8), at = reserved + 2 * fat + (last + 1 - 2) * 64;
  r.b.disk.badWrites = {{at, at + 64}};
  Note saved;
  CHECK(tape->finish({500}, saved));
  CHECK_EQ(saved.samples, 32000u);
  CHECK(!r.l->readText(saved.number, Part::Moments, t) && !saved.moments);
  r.b.disk.badWrites.clear();
  tape.reset();
  healthy(r.b.disk.image);
}

// ---- Cards ------------------------------------------------------------------------------------
TEST(AC_STO_1_a_lost_list_comes_back_from_the_recordings) {
  const sim::Image card = cardWithNotes(12);
  View before;
  std::map<uint32_t, std::string> sounds;
  std::map<uint32_t, Note> rows;
  {
    Rig whole(card);
    before = look(*whole.l);
    for (uint32_t n = 1; n <= 12; n++) {
      sounds[n] = soundOf(*whole.l, n);
      CHECK(whole.l->find(n, rows[n]));
    }
  }
  const std::vector<std::vector<const char*>> losses = {
      {"STATE1.DAT"}, {"STATE2.DAT"}, {"STATE1.DAT", "STATE2.DAT"}, {"ALIVE.DAT"}, {"N00000/ROWS.DAT"},
      {"STATE1.DAT", "STATE2.DAT", "ALIVE.DAT", "N00000/ROWS.DAT"}};
  for (bool damaged : {false, true}) for (const auto& files : losses) {
    sim::Image i = card;
    bool noRows = false;
    for (const char* f : files) {
      if (damaged) for (uint32_t s = 0; s < (std::strstr(f, "ROWS") ? 13u : 1u); s++) damageFile(i, std::string(kData) + f, s * 512 + 40);
      else CHECK(removeFile(i, std::string(kData) + f));
      noRows = noRows || std::strstr(f, "ROWS");
    }
    Rig r(i);
    const View now = look(*r.l);
    CHECK_EQ(now.notes.size(), 12u);
    CHECK_EQ(now.rest, before.rest);
    CHECK_EQ(now.sizes, before.sizes);
    if (!noRows) CHECK(now == before);
    for (uint32_t n = 1; n <= 12; n++) {
      CHECK(soundOf(*r.l, n) == sounds[n]);
      Note a;
      const Note& b = rows[n];
      CHECK(r.l->find(n, a));
      CHECK(a.created == b.created && a.samples == b.samples && a.text == b.text && a.preview == b.preview && a.insights == b.insights);
    }
    const uint64_t writes = r.b.disk.writes;
    CHECK_EQ(r.again(), CardState::Ready);
    CHECK(look(*r.l) == now);
    CHECK_EQ(r.b.disk.writes, writes);                 // repaired once
    CHECK_EQ(r.note(), 13u);
    healthy(r.b.disk.image);
  }
  // A recording that is missing from the list is added.
  sim::Image i = card;
  addFile(i, std::string(kData) + "N00000/00000040.WAV", contents(card, examine(card).files.at(std::string(kData) + "N00000/00000002.WAV")));
  Rig r(i);
  CHECK_EQ(r.l->count(), 13u);
  CHECK_EQ(r.note(), 41u);
}
TEST(REQ_STO_3_a_damaged_part_never_hides_the_note) {
  const sim::Image card = cardWithNotes(3);
  for (const char* end : {"TXT", "INS", "MOM"}) for (int how = 0; how < 3; how++) {
    sim::Image i = card;
    const std::string path = std::string(kData) + "N00000/00000003." + end;
    if (how == 2) CHECK(removeFile(i, path));
    else damageFile(i, path, how ? 34 : 2);
    Rig r(i);
    CHECK_EQ(r.l->count(), 3u);
    std::string t;
    const Part part = !std::strcmp(end, "TXT") ? Part::Text : !std::strcmp(end, "INS") ? Part::Insights : Part::Moments;
    CHECK(!r.l->readText(3, part, t));
    Note n;
    CHECK(r.l->find(3, n));
    if (part == Part::Text) CHECK(n.text == model::TextState::None);   // so that it is made again
    if (part == Part::Insights) CHECK(!n.insights);
    CHECK(!soundOf(*r.l, 3).empty());
    if (part != Part::Moments) CHECK(r.l->writeText(3, part, "new words") && r.l->readText(3, part, t) && t == "new words");
    CHECK_EQ(r.l->remove(3), Removal::Done);
    healthy(r.b.disk.image);
  }
}
TEST(AC_STO_2_unusable_cards_are_not_changed) {
  const sim::Image good = cardWithNotes(2);
  const uint32_t start = 2048;
  const auto with = [&](uint32_t sector, const std::function<void(sim::Sector&)>& change) {
    sim::Image i = good;
    sim::Sector s;
    std::memcpy(s.data(), i.at(sector), s.size());
    change(s);
    i.set(sector, s.data());
    return i;
  };
  const std::vector<std::pair<const char*, sim::Image>> cards = {
      {"empty", sim::Image(1000000)},
      {"tiny", sim::Image(1)},
      {"exFAT", with(start, [](sim::Sector& s) { s = {}, s[0] = 0xEB, s[1] = 0x76, s[2] = 0x90, std::memcpy(&s[3], "EXFAT   ", 8), s[510] = 0x55, s[511] = 0xAA; })},
      {"NTFS", with(start, [](sim::Sector& s) { s = {}, s[0] = 0xEB, s[1] = 0x52, s[2] = 0x90, std::memcpy(&s[3], "NTFS    ", 8), s[12] = 2, s[13] = 8, s[510] = 0x55, s[511] = 0xAA; })},
      {"no partition", with(0, [](sim::Sector& s) { std::fill(s.begin() + 446, s.begin() + 510, uint8_t(0)); })},
      {"no table", with(0, [](sim::Sector& s) { s = {}; })},
      {"damaged start", with(start, [](sim::Sector& s) { s[11] = 77, s[14] = 0, s[15] = 0; })},
      {"damaged FAT", with(start + 32, [](sim::Sector& s) { s.fill(0xA5); })},
      {"empty FAT", with(start + 32, [](sim::Sector& s) { s = {}; })},
  };
  for (const auto& [name, card] : cards) {
    Rig r(card, false);
    const CardState s = r.l->open();
    if (s != CardState::Missing) std::printf("  %s: %d\n", name, int(s));
    CHECK_EQ(s, CardState::Missing);
    CHECK(r.l->record(r.b.now) == nullptr);
    CHECK(!r.l->eraseEverything());
    CHECK(r.b.disk.image.same(card));
    CHECK_EQ(r.b.disk.writes, 0u);
  }
  Rig none(good, false);
  none.b.disk.present = false;
  CHECK_EQ(none.l->open(), CardState::Missing);
  Rig unreadable(good, false);
  unreadable.b.disk.badReads = {{0, 100000}};
  CHECK_EQ(unreadable.l->open(), CardState::Missing);
  CHECK_EQ(unreadable.b.disk.writes, 0u);
  Rig noTable(cardWithNotes(2, {.partition = false}), false);   // FAT32 without a partition table is fine
  CHECK_EQ(noTable.l->open(), CardState::Ready);
  CHECK_EQ(noTable.l->count(), 2u);
}
TEST(LIB_the_cost_of_formatting_stays_with_the_note) {
  Rig r(cardWithNotes(2));
  Note n;
  CHECK(r.l->find(2, n));
  CHECK_EQ(n.formattedCost, 0u);                       // not known, as in lines of older versions
  CHECK(r.l->writeText(2, Part::Formatted, "# A") && r.l->find(2, n));
  CHECK(n.language.empty() && n.translation == model::Translation::None);
  n.formattedCost = 1'234'567, n.language = "ja", n.translation = model::Translation::Done;
  CHECK(r.l->update(n));
  CHECK_EQ(r.again(), CardState::Ready);
  CHECK(r.l->find(2, n) && n.formatted);
  CHECK_EQ(n.formattedCost, 1'234'567u);
  CHECK(n.language == "ja" && n.translation == model::Translation::Done);
  CHECK(r.l->find(1, n));
  CHECK_EQ(n.formattedCost, 0u);
}
TEST(AC_STO_2_read_only_card_can_be_read_but_not_changed) {
  const sim::Image card = cardWithNotes(5);
  Rig r(card, false);
  r.b.disk.readOnly = true;
  CHECK_EQ(r.l->open(), CardState::ReadOnly);
  CHECK(r.l->card().readOnly);
  CHECK_EQ(r.l->count(), 5u);
  CHECK(!soundOf(*r.l, 5).empty());
  CHECK(r.l->record(r.b.now) == nullptr);
  Note n;
  CHECK(r.l->find(5, n) && !r.l->update(n) && !r.l->writeText(5, Part::Text, "x"));
  CHECK_EQ(r.l->remove(5), Removal::Failed);
  CHECK_EQ(r.l->removeAll(), Removal::Failed);
  CHECK(!r.l->eraseEverything() && !r.l->saveBlob("a.bin", "x") && !r.l->nextScreenshot());
  while (r.l->tidy()) {}
  CHECK(r.b.disk.image.same(card));
}
TEST(AC_STO_2_read_only_card_after_a_power_cut_shows_the_new_state) {
  std::vector<sim::Write> log;
  Rig r(cardWithNotes(5));
  sim::Image cut = r.b.disk.image;
  r.b.disk.log = &log;
  CHECK_EQ(r.l->remove(2), Removal::Done);
  // In the middle of the last steps: the journal is complete, its contents are only partly in place.
  size_t journal = 0;
  for (size_t i = 0; i < log.size(); i++) if (!std::memcmp(log[i].data.data(), "JRN1", 4)) journal = i;
  uint32_t entries = log[journal].data[4];
  for (size_t i = 0; i <= journal + entries + 2; i++) cut.set(log[i].sector, log[i].data.data());
  Rig ro(cut, false);
  ro.b.disk.readOnly = true;
  CHECK_EQ(ro.l->open(), CardState::ReadOnly);
  CHECK_EQ(ro.l->count(), 4u);
  Note n;
  CHECK(!ro.l->find(2, n) && ro.l->find(1, n));
  CHECK(ro.b.disk.image.same(cut));
}
TEST(AC_STO_3_the_card_is_removed_at_any_moment) {
  const sim::Image card = cardWithNotes(4);
  const auto work = [](Rig& r) {
    std::string t;
    std::vector<Note> notes;
    r.note(6, {100});
    r.l->writeText(4, Part::Text, "other words");
    soundOf(*r.l, 3);
    r.l->list(0, 5, notes);
    r.l->remove(1);
    r.l->saveBlob("small-1.json", "sun");
    r.l->screenshots();
  };
  uint64_t calls = 0;
  Rig count(card);
  count.b.disk.wait = [&](int64_t) { calls++; };
  work(count);
  CHECK(calls > 60);
  for (uint64_t at = 0; at < calls; at++) {
    Rig r(card);
    uint64_t now = 0;
    r.b.disk.wait = [&](int64_t) { if (now++ == at) r.b.disk.present = false; };
    work(r);
    r.l->tidy();
    if (r.l->state() != CardState::Missing) { CHECK_EQ(r.l->state(), CardState::Missing); break; }
    CHECK_EQ(r.l->count(), 0u);
    CHECK(r.l->read(3, Part::Audio) == nullptr);       // nothing old is playable
    r.b.disk.present = true, r.b.disk.wait = nullptr;
    CHECK_EQ(r.l->open(), CardState::Ready);
    CHECK(r.l->count() >= 3);
    for (uint32_t n = 2; n <= 4; n++) CHECK(!soundOf(*r.l, n).empty());
    CHECK(r.note() > 0);
    healthy(r.b.disk.image);
    if (check::failures()) { std::printf("  at access %llu\n", static_cast<unsigned long long>(at)); break; }
  }
  // Another card in its place, without a restart.
  Rig r(card);
  r.b.disk.present = false;
  auto old = r.l->read(3, Part::Audio);
  CHECK(old == nullptr);
  r.b.disk.image = cardWithNotes(1), r.b.disk.present = true;
  CHECK_EQ(r.l->open(), CardState::Ready);
  CHECK_EQ(r.l->count(), 1u);
}
TEST(AC_STO_3_an_open_reader_notices_another_card) {
  Rig r(cardWithNotes(4));
  auto reader = r.l->read(3, Part::Audio);
  CHECK(reader != nullptr);
  r.again();
  char c;
  CHECK_EQ(reader->read(&c, 1), -1);
  reader.reset();
  CHECK_EQ(r.l->remove(3), Removal::Done);
}
TEST(AC_STO_4_notes_with_damaged_sound_stay_and_can_be_deleted) {
  const sim::Image card = cardWithNotes(4);
  const std::string path = std::string(kData) + "N00000/00000003.WAV", all = contents(card, examine(card).files.at(path));
  for (int how = 0; how < 4; how++) {
    sim::Image i = card;
    if (how == 0) damageFile(i, path, 1);
    else CHECK(removeFile(i, path));
    if (how == 1) addFile(i, path, "");
    if (how == 2) addFile(i, path, all.substr(0, 9000));
    Rig r(i);
    CHECK_EQ(r.l->count(), 4u);
    Note n;
    CHECK(r.l->find(3, n));
    std::vector<int16_t> s;
    CHECK(!wavSamples(soundOf(*r.l, 3), s));
    CHECK_EQ(r.l->remove(3), Removal::Done);
    CHECK_EQ(r.l->count(), 3u);
    CHECK_EQ(r.again(), CardState::Ready);
    CHECK_EQ(r.l->count(), 3u);
    healthy(r.b.disk.image);
  }
}
TEST(AC_STO_5_opening_costs_the_same_with_1000_notes) {
  Rig r(sim::formatFat32({.megabytes = 8192}));
  std::vector<Note> page;
  for (int notes : {10, 100, 1000}) {
    while (r.l->count() < uint32_t(notes)) if (!r.note(0.02)) break;
    CHECK_EQ(r.l->count(), uint32_t(notes));
    CHECK_EQ(r.l->writeText(uint32_t(notes), Part::Text, "words"), true);
    r.l->close();
    const uint64_t before = r.b.disk.reads;
    CHECK_EQ(r.l->open(), CardState::Ready);
    CHECK(r.l->list(0, 10, page));
    const uint64_t kb = (r.b.disk.reads - before) / 2;
    std::printf("  %d notes: %llu KB to open and show the first page\n", notes, static_cast<unsigned long long>(kb));
    CHECK(kb <= 64);
    CHECK_EQ(page.size(), 10u);
    CHECK_EQ(page[0].number, uint32_t(notes));
  }
  uint64_t most = 0;
  uint32_t expected = 1000;
  for (uint32_t from = 0; from < 1000; from += 10) {
    const uint64_t before = r.b.disk.reads;
    CHECK(r.l->list(from, 10, page));
    most = std::max(most, r.b.disk.reads - before);
    for (const Note& n : page) CHECK_EQ(n.number, expected--);
  }
  CHECK(most <= 64);                                   // 32 KB for any page
  uint32_t position = 0;
  Note n;
  CHECK(r.l->find(250, n, &position));
  CHECK_EQ(position, 750u);
}
TEST(AC_STO_6_cards_of_other_recorders_are_left_alone) {
  const std::string wav = contents(cardWithNotes(1), examine(cardWithNotes(1)).files.at(std::string(kData) + "N00000/00000001.WAV"));
  std::vector<sim::Image> cards(5, sim::formatFat32());
  // Invented layouts of recorders that do not exist.
  addFile(cards[0], "/memos/2030-01-02 0915/sound.wav", wav), addFile(cards[0], "/memos/2030-01-02 0915/sound.txt", "invented");
  for (int i = 1; i < 4; i++) addFile(cards[1], "/REC/R000" + std::to_string(i) + ".WAV", wav);
  addFile(cards[1], "/REC/CATALOG.DAT", "xxxx");
  addFile(cards[2], "/voice/library.json", "{}"), addFile(cards[2], "/voice/a.wav", wav);
  for (int i = 1; i < 4; i++) addFile(cards[3], "/N" + std::to_string(i) + "/take.wav", wav);
  addFile(cards[4], "/RECORDER/0001.WAV", wav), addFile(cards[4], "/RECORDER/0001.TXT", "same folder name, not ours");
  for (size_t i = 0; i < cards.size(); i++) {
    Rig r(cards[i], false);
    const CardState s = r.l->open();
    if (s != CardState::Foreign) std::printf("  layout %zu\n", i);
    CHECK_EQ(s, CardState::Foreign);
    CHECK_EQ(r.l->count(), 0u);
    CHECK(r.l->record(r.b.now) == nullptr && !r.l->saveBlob("a.bin", "x") && !r.l->nextScreenshot() && !r.l->eraseEverything());
    while (r.l->tidy()) {}
    CHECK(r.b.disk.image.same(cards[i]));
  }
  std::vector<sim::Image> fine(3, sim::formatFat32());
  addFile(fine[1], "/DCIM/100TEST/IMG_0001.JPG", std::string(9000, 'j')), addFile(fine[1], "/letters/note to self.txt", "milk");
  addFile(fine[2], "/Music/Artist/one song.mp3", std::string(9000, 'm')), addFile(fine[2], "/Music/Artist/cover.jpg", "c");
  for (auto& card : fine) {
    Rig r(card);
    CHECK(r.b.disk.image.same(card));                  // nothing is written before there is a note
    CHECK_EQ(r.note(), 1u);
    const Report a = examine(card), b = examine(r.b.disk.image);
    for (const auto& [path, f] : a.files) if (!f.folder) CHECK(b.files.count(path) && sameFile(card, f, r.b.disk.image, b.files.at(path)));
    healthy(r.b.disk.image);
  }
}

// ---- Removing -----------------------------------------------------------------------------------
TEST(REQ_SEC_6_erase_removes_everything_of_ours_and_nothing_else) {
  sim::Image card = cardWithNotes(9);
  Rig r(card);
  r.l->hide(4, true);
  r.l->nextScreenshot();
  CHECK(r.l->eraseEverything());
  CHECK_EQ(r.l->count(), 0u);
  std::set<std::string> left;
  for (const auto& f : examine(r.b.disk.image).files) left.insert(f.first);
  CHECK(left == (std::set<std::string>{"/DCIM", "/DCIM/100TEST", "/DCIM/100TEST/picture one.jpg", "/shopping list.txt"}));
  healthy(r.b.disk.image);
  CHECK_EQ(r.again(), CardState::Ready);
  CHECK(r.l->screenshots().empty());
  CHECK_EQ(r.note(), 1u);
  // A file someone put between ours survives.
  for (const char* path : {"/RECORDER/mine.txt", "/RECORDER/DATA/mine.txt", "/RECORDER/DATA/N00000/mine.txt", "/RECORDER/DATA/PRIVATE/my own.txt", "/RECORDER/DATA/TRASH/mine.txt"}) {
    sim::Image i = card;
    addFile(i, path, "not of the Recorder");
    Rig q(i);
    CHECK_EQ(q.l->count(), 9u);
    CHECK(q.l->eraseEverything());
    const Report rest = examine(q.b.disk.image);
    CHECK(rest.files.count(path) && contents(q.b.disk.image, rest.files.at(path)) == "not of the Recorder");
    for (const auto& f : rest.files) if (!f.second.folder) CHECK(f.first == path || f.first[1] == 'D' || f.first[1] == 's');
    healthy(q.b.disk.image);
    CHECK_EQ(q.again(), CardState::Ready);
    CHECK_EQ(q.l->count(), 0u);
    CHECK_EQ(q.note(), 1u);
  }
}
TEST(REQ_SEC_6_erase_does_not_claim_what_it_could_not_do) {
  sim::Image i = cardWithNotes(3);
  damageFile(i, std::string(kData) + "PRIVATE/large-one.bin", 1);   // ours, but it cannot be told any more
  Rig q(i);
  CHECK(!q.l->eraseEverything());
  CHECK_EQ(q.l->count(), 0u);
  Rig r(cardWithNotes(9));
  uint64_t calls = 0;
  r.b.disk.wait = [&](int64_t) { if (++calls == 40) r.b.disk.writeErrors = true; };
  CHECK(!r.l->eraseEverything());
  r.b.disk.wait = nullptr, r.b.disk.writeErrors = false;
  CHECK_EQ(r.again(), CardState::Ready);
  for (uint32_t n = 1; n <= 9; n++) { Note x; if (r.l->find(n, x)) CHECK(!soundOf(*r.l, n).empty()); }
  healthy(r.b.disk.image);
}
TEST(DEL_what_a_removal_answers) {
  Rig r(cardWithNotes(6));
  Note n;
  CHECK(r.l->find(5, n));
  const int64_t other = n.created + 1;
  CHECK_EQ(r.l->remove(77), Removal::NotFound);
  CHECK_EQ(r.l->remove(5, &other), Removal::Changed);
  { auto reader = r.l->read(5, Part::Audio); CHECK_EQ(r.l->remove(5), Removal::Busy); CHECK_EQ(r.l->removeAll(), Removal::Busy); }
  CHECK(r.l->hide(5, true));
  CHECK_EQ(r.l->count(), 5u);
  CHECK(!r.l->find(5, n));
  std::vector<Note> notes;
  CHECK(r.l->list(0, 9, notes));
  for (const Note& x : notes) CHECK(x.number != 5);
  CHECK(r.l->hide(5, false) && r.l->find(5, n));
  CHECK(r.l->hide(5, true));
  CHECK_EQ(r.l->remove(5, &n.created), Removal::Done);
  CHECK_EQ(r.l->remove(5), Removal::NotFound);
  CHECK_EQ(r.l->count(), 5u);
  auto tape = r.l->record(r.b.now);
  CHECK_EQ(r.l->remove(1), Removal::Done);             // another note may go while one is recorded
  int16_t s[800] = {1};
  CHECK(tape->append(s, 800) && tape->finish({}, n));
  tape.reset();
  CHECK(r.l->hide(2, true));
  CHECK_EQ(r.l->removeAll(), Removal::Done);
  CHECK_EQ(r.l->count(), 0u);
  CHECK_EQ(r.l->screenshots().size(), 1u);             // only notes go
  healthy(r.b.disk.image);
}
TEST(REQ_DEL_4_a_note_that_cannot_be_removed_stays_whole) {
  sim::Image i = cardWithNotes(3);
  Rig r(i);
  const View before = look(*r.l);
  r.b.disk.writeErrors = true;
  CHECK_EQ(r.l->remove(3), Removal::Failed);
  CHECK(look(*r.l) == before);
  r.b.disk.writeErrors = false;
  CHECK_EQ(r.l->remove(3), Removal::Done);
  healthy(r.b.disk.image);
}

// ---- Other files, space, leftovers ------------------------------------------------------------------
TEST(LIB_screenshots_and_private_files) {
  Rig r(cardWithNotes(0));
  const uint8_t png[] = {1, 2, 3};
  for (const char* bad : {"../x.png", "screenshot-.png", "screenshot-1/2.png", "a.png", ""}) CHECK(!r.l->saveScreenshot(bad, png, 3));
  for (const char* bad : {"", "..", "a/b", "a\\b", ".x"}) CHECK(!r.l->saveBlob(bad, "x"));
  const uint32_t first = r.l->nextScreenshot();
  CHECK(first > 0);
  CHECK(r.l->saveScreenshot("screenshot-0205-home.png", png, 3));
  CHECK_EQ(r.again(), CardState::Ready);
  CHECK_EQ(r.l->nextScreenshot(), 206u);
  CHECK(r.l->saveBlob("small-1.json", "rain") && r.l->saveBlob("small-1.json", ""));
  std::string t = "old";
  CHECK(r.l->loadBlob("small-1.json", t, 10) && t.empty());
  CHECK(r.l->saveBlob("small-1.json", "sunshine") && !r.l->loadBlob("small-1.json", t, 3) && r.l->loadBlob("small-1.json", t, 8));
  CHECK_EQ(t, "sunshine");
}
TEST(LIB_usage_is_kept_and_right) {
  Rig r(cardWithNotes(7));
  const auto compare = [&] {
    services::Usage u;
    CHECK(r.l->usage(u));
    const Report now = examine(r.b.disk.image);
    uint64_t wav = 0, made = 0, shots = 0;
    for (const auto& [path, f] : now.files) {
      if (path.find("/N0") == path.npos || path.find("ROWS") != path.npos) { if (path.find("screenshot") != path.npos) shots += f.size; continue; }
      if (f.folder) continue;
      (path.find(".WAV") != path.npos ? wav : made) += f.size;
    }
    CHECK_EQ(u.recordings, wav);
    CHECK_EQ(u.generated, made);
    CHECK_EQ(u.screenshots, shots);
    CHECK_EQ(u.free, uint64_t(now.free) * 32768);
  };
  compare();
  r.note(3, {5}), compare();
  r.l->writeText(2, Part::Text, std::string(50000, 'x')), compare();
  r.l->remove(1), compare();
  const uint64_t reads = r.b.disk.reads;
  services::Usage u;
  r.l->usage(u), r.l->enoughSpace();
  CHECK_EQ(r.b.disk.reads, reads);                     // no scan
}
TEST(LIB_free_space_of_an_unknown_card_is_counted_when_idle) {
  sim::Image i = sim::formatFat32({.megabytes = 8192, .freeCount = false});
  Rig r(i);
  uint64_t before = r.b.disk.reads;
  CHECK(r.l->enoughSpace());
  CHECK(r.b.disk.reads - before < 64);                 // stops as soon as 10 MB are found
  CHECK_EQ(r.note(), 1u);
  int steps = 0;
  for (before = r.b.disk.reads; r.l->tidy(); steps++, before = r.b.disk.reads) CHECK(r.b.disk.reads - before <= 40);
  CHECK(steps < 200);
  const Report now = examine(r.b.disk.image);
  CHECK_EQ(now.free, now.freeStated);
}
TEST(LIB_repeated_cuts_leave_nothing_behind) {
  Rig r(cardWithNotes(3));
  sim::Image card = r.b.disk.image;
  for (int round = 0; round < 60; round++) {
    Board b(card);
    b.disk.cutAfter = 5 + round * 13;
    b.disk.last = sim::Card::Last(round % 3);
    auto l = services::makeLibrary(b);
    if (l->open() == CardState::Ready) {
      if (auto tape = l->record(b.now)) {
        std::vector<int16_t> s(16000, 3);
        for (int k = 0; k < 12 && tape->append(s.data(), s.size()); k++) {}
        Note n;
        tape->finish({1}, n);
      }
      l->writeText(2, Part::Text, std::string(size_t(round * 1000), 'y'));
      l->remove(l->count() + 1);
    }
    CHECK(b.disk.off());
    card = b.disk.image;
  }
  // Not a cluster more in use than on a card where this never happened.
  uint32_t free[2];
  for (int i = 0; i < 2; i++) {
    Rig last(i ? card : cardWithNotes(3));
    CHECK(!soundOf(*last.l, 1).empty());
    CHECK_EQ(last.l->removeAll(), Removal::Done);
    healthy(last.b.disk.image);
    free[i] = examine(last.b.disk.image).free;
  }
  CHECK_EQ(free[1], free[0]);
}
TEST(LIB_a_card_used_in_a_computer_after_a_cut_keeps_its_new_files) {
  std::vector<sim::Write> log;
  Rig r(cardWithNotes(5));
  const sim::Image start = r.b.disk.image;
  r.b.disk.log = &log;
  CHECK_EQ(r.l->remove(2), Removal::Done);
  sim::Image cut = start;
  size_t whole = 0;
  for (size_t i = 0; i < log.size(); i++) if (!std::memcmp(log[i].data.data(), "JRN1", 4)) { whole = i + log[i].data[4]; break; }
  for (size_t i = 0; i <= whole; i++) cut.set(log[i].sector, log[i].data.data());   // committed, nothing in place yet
  addFile(cut, "/from the computer.txt", std::string(100000, 'c'));
  Rig after(cut);
  const Report now = examine(after.b.disk.image);
  CHECK(now.files.count("/from the computer.txt") && contents(after.b.disk.image, now.files.at("/from the computer.txt")) == std::string(100000, 'c'));
  CHECK_EQ(after.l->count(), 5u);                      // the removal is not repeated over the computer's changes
  healthy(after.b.disk.image);
}
TEST(LIB_one_failed_transfer_is_repeated) {
  Rig r(cardWithNotes(2));
  int calls = 0;
  r.b.disk.wait = [&](int64_t) { r.b.disk.badReads.clear(); if (++calls % 5 == 0) r.b.disk.badReads = {{0, 8000000}}; };
  std::string t;
  for (int i = 0; i < 20; i++) CHECK(r.l->readText(2, Part::Text, t));
  CHECK_EQ(r.l->state(), CardState::Ready);
  CHECK(calls > 20);
}
TEST(LIB_reading_goes_on_while_recording) {
  Rig r(cardWithNotes(3));
  const std::string right = soundOf(*r.l, 2);
  bool same = true, wrote = true;
  std::thread other([&] {
    for (int i = 0; i < 40; i++) {
      same = same && soundOf(*r.l, 2) == right;
      if (i % 4 == 0) wrote = r.l->writeText(3, Part::Formatted, std::string(90000, char('a' + i % 20))) && wrote;
    }
  });
  const uint32_t n = r.note(60);
  other.join();
  CHECK(same && wrote);
  CHECK(plays(*r.l, n, 60 * 16000));
  healthy(r.b.disk.image);
}

TEST(REQ_STO_3_a_note_copied_in_with_a_far_number_does_not_block_recording) {
  for (const char* number : {"55", "90", "99"}) {
    sim::Image i = cardWithNotes(3, {.megabytes = 4096, .sectorsPerCluster = 64});
    addFile(i, std::string(kData) + "N00000/000000" + number + ".WAV", contents(i, examine(i).files.at(std::string(kData) + "N00000/00000002.WAV")));
    Rig r(i);
    CHECK_EQ(r.l->count(), 4u);
    CHECK_EQ(r.note(), uint32_t(std::atoi(number)) + 1);
    CHECK_EQ(r.again(), CardState::Ready);
    CHECK_EQ(r.l->count(), 5u);
    healthy(r.b.disk.image);
  }
}
TEST(REQ_DEL_delete_all_stops_at_the_number_it_was_asked_for) {
  Rig r(cardWithNotes(12));
  CHECK_EQ(r.l->removeAll(10), Removal::Done);
  CHECK_EQ(r.l->count(), 2u);
  CHECK_EQ(r.l->removeAll(), Removal::Done);
  CHECK_EQ(r.l->count(), 0u);
}
