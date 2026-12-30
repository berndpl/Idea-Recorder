#include "tests/support/cuts.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace cardtest {
namespace {
using services::CardState;
using services::Part;
constexpr const char* kPrivate[] = {"large-one.bin", "small-1.json", "battery.dat"};

std::string text(const char* what, int n, size_t size) {
  std::string s = std::string(what) + " " + std::to_string(n) + ": ";
  while (s.size() < size) s += "invented words " + std::to_string(s.size() * 31 % 977) + ", ";
  return s;
}
uint32_t hash(const std::string& s) {
  uint32_t h = 2166136261u;
  for (char c : s) h = (h ^ uint8_t(c)) * 16777619u;
  return h;
}
bool foreign(const std::string& path) { return path.compare(0, 9, "/RECORDER") != 0; }
bool isWav(const std::string& path) { return path.size() > 4 && !path.compare(path.size() - 4, 4, ".WAV"); }
uint32_t numberOf(const std::string& path) { return uint32_t(std::strtoul(path.c_str() + path.rfind('/') + 1, nullptr, 10)); }
}  // namespace

int16_t soundAt(uint32_t i) { return int16_t((i * 2654435761u) >> 18) ; }

View look(services::Library& l) {
  View v;
  std::vector<model::Note> notes;
  for (uint32_t from = 0; from < l.count(); from += 50) {
    if (!l.list(from, 50, notes)) { v.rest = "list failed"; return v; }
    for (const model::Note& n : notes) {
      char line[160];
      std::snprintf(line, sizeof line, "%lld %u %u %d%d%d%d %u %lld ", static_cast<long long>(n.created), n.samples, n.audioBytes, int(n.text),
                    n.insights, n.formatted, n.compact, n.attempts, static_cast<long long>(n.retryAt));
      std::string s = line + n.title + "|" + n.category + "|" + n.preview + "|";
      for (uint8_t b : n.wave) s += char('a' + b);
      for (Part p : {Part::Text, Part::Formatted, Part::Insights, Part::Moments}) {
        std::string t;
        s += l.readText(n.number, p, t) ? " " + std::to_string(t.size()) + ":" + std::to_string(hash(t)) : " -";
      }
      if (auto r = l.read(n.number, Part::Compact)) {
        std::string t(r->size(), 0);
        s += r->read(t.data(), t.size()) == int(t.size()) ? " mp3 " + std::to_string(hash(t)) : " mp3 damaged";
      }
      if (!v.notes.emplace(n.number, s).second) v.rest += "number twice ";
    }
  }
  if (v.notes.size() != l.count()) v.rest += "wrong count ";
  for (const services::Screenshot& s : l.screenshots()) {
    auto r = l.readScreenshot(s.name);
    std::string t(s.size, 0);
    const bool ok = r && r->size() == s.size && r->read(t.data(), t.size()) == int(t.size());
    v.rest += s.name + " " + std::to_string(s.size) + ":" + (ok ? std::to_string(hash(t)) : "damaged") + "\n";
  }
  for (const char* name : kPrivate) {
    std::string t;
    v.rest += std::string(name) + (l.loadBlob(name, t, 1 << 20) ? " " + std::to_string(hash(t)) : " -") + "\n";
  }
  services::Usage u;
  l.usage(u);
  for (uint64_t p : u.parts) v.sizes += std::to_string(p) + " ";
  v.sizes += std::to_string(u.screenshots);
  return v;
}

void Script::step(Kind kind, const std::function<bool()>& run) {
  Step s{kind, log_.size(), 0, {}, 0, 0};
  if (!run()) ok = false;
  s.to = log_.size();
  const size_t before = log_.size();
  s.after = look(library);
  if (log_.size() != before) ok = false;               // looking must not write
  steps.push_back(std::move(s));
}
void Script::record(double seconds, const std::vector<uint32_t>& moments, bool byCaller) {
  uint32_t number = 0;
  const uint32_t all = uint32_t(seconds * 16000);
  fed.push_back({log_.size(), 0});
  step(Kind::Recording, [&] {
    auto r = library.record(board.now);
    if (!r) return false;
    number = r->number();
    given.push_back({log_.size(), number});
    int16_t piece[1600];
    for (uint32_t at = 0; at < all;) {
      const uint32_t n = std::min(all - at, 1600u);
      for (uint32_t i = 0; i < n; i++) piece[i] = soundAt(at + i);
      at += n;
      fed.push_back({log_.size(), at});                // captured before the writes that follow
      if (!r->append(piece, n)) return false;
      if (byCaller && at % 64000 == 0 && !r->checkpoint()) return false;
    }
    model::Note note;
    return r->finish(moments, note) && note.samples == all;
  });
  steps.back().number = number, steps.back().samples = all;
}

namespace {
struct Checker {
  const sim::Image& before;
  const Script& script;
  const View& start;
  Report first;
  Result& result;

  void fail(int rule, uint64_t cut, const std::string& what) {
    result.failures[rule]++;
    if (result.examples.size() < 12) result.examples.push_back("I" + std::to_string(rule) + " cut " + std::to_string(cut) + ": " + what);
  }
  // Starts the library on `card` after a cut behind write `cut`; returns the writes of the recovery.
  std::vector<sim::Write> check(const sim::Image& card, uint64_t cut, const std::string& where) {
    std::vector<sim::Write> recovery;
    const auto bad = [&](int rule, const std::string& what) { fail(rule, cut, where + what); };
    Board b(card);
    b.disk.log = &recovery;
    auto l = services::makeLibrary(b);
    if (l->open() != CardState::Ready) { bad(1, "does not start"); return recovery; }
    result.mostRecovery = std::max(result.mostRecovery, uint32_t(recovery.size()));
    const View now = look(*l);
    b.disk.log = nullptr;
    const sim::Image after = b.disk.image;

    // Which states are allowed at this point?
    size_t done = 0;
    while (done < script.steps.size() && script.steps[done].to <= cut) done++;
    const View& old = done ? script.steps[done - 1].after : start;
    const Script::Step* next = done < script.steps.size() ? &script.steps[done] : nullptr;
    uint32_t captured = 0, given = 0;
    for (const auto& f : script.fed) if (f.writes <= cut) captured = f.samples;
    for (const auto& g : script.given) if (g.first <= cut) given = std::max(given, g.second);
    for (const auto& n : start.notes) given = std::max(given, n.first);

    const Report r = examine(after);
    for (const std::string& e : r.errors) bad(7, e);
    result.mostLost = std::max(result.mostLost, r.lost);
    if (r.lost) bad(7, std::to_string(r.lost) + " lost clusters");
    if (r.excess) bad(7, "clusters behind the end of a file");
    if (r.freeStated != r.free && r.freeStated != 0xFFFFFFFF) bad(7, "wrong free count");
    if (!r.fatsEqual) bad(7, "the two FATs differ");
    for (const auto& [path, f] : first.files) if (foreign(path) && !f.folder) {
      const auto it = r.files.find(path);
      if (it == r.files.end() || !sameFile(before, f, after, it->second)) bad(7, path + " changed");
    }

    // I2: the sound of every note that is still listed, or that nobody asked to remove.
    bool erased = false;
    bool sound = true;
    for (const auto& [path, f] : first.files) {
      if (foreign(path) || !isWav(path)) continue;
      const uint32_t n = numberOf(path);
      const auto it = r.files.find(path);
      const bool same = it != r.files.end() && sameFile(before, f, after, it->second);
      if (now.notes.count(n) ? !same : it != r.files.end()) sound = false, bad(now.notes.count(n) ? 2 : 6, path + (same ? " is not listed" : " is damaged"));
    }
    const bool isOld = now == old, isNew = next && now == next->after;
    const Kind kind = next ? next->kind : Kind::Atomic;
    if (!isOld && !isNew) {
      if (kind == Kind::Atomic) {
        bad(4, "neither the old nor the new state");
      } else if (kind == Kind::Recording) {
        // One more note, whose sound is a beginning of what was captured.
        View without = now;
        const uint32_t n = without.notes.empty() ? 0 : without.notes.rbegin()->first;
        without.notes.erase(n);
        if (without.notes != old.notes || without.rest != old.rest) bad(4, "other data changed");
        std::vector<int16_t> samples;
        bool found = false;
        for (const auto& [path, f] : r.files) if (isWav(path) && numberOf(path) == n) {
          found = wavSamples(contents(after, f), samples);
        }
        if (!found) bad(3, "no valid recording");
        if (n != given) bad(3, "wrong number");
        for (uint32_t i = 0; i < samples.size(); i++) if (samples[i] != soundAt(i)) { bad(3, "wrong sound"); break; }
        if (samples.size() + 5 * 16000 < captured) bad(3, "misses " + std::to_string(captured - samples.size()) + " samples");
      } else if (kind == Kind::RemoveAll) {
        if (now.rest != old.rest) bad(4, "other data changed");
        for (const auto& [n, s] : now.notes) if (!old.notes.count(n) || old.notes.at(n) != s) bad(4, "note " + std::to_string(n) + " changed");
      } else {
        bad(6, "neither complete nor as before");
      }
    } else if (isOld && kind == Kind::Recording && captured > 5 * 16000) {
      bad(3, "recording lost, " + std::to_string(captured) + " samples");
    }
    if (kind == Kind::Erase || (done && script.steps[done - 1].kind == Kind::Erase)) {
      erased = now.notes.empty();
      if (erased) for (const auto& f : r.files) if (!foreign(f.first)) { bad(6, "erased, but there is " + f.first); break; }
    }
    if (!sound && !now.notes.empty() && erased) bad(6, "sound without a list");

    // I8: the second start writes nothing, and recording goes on. I5: with a new number.
    l->close();
    const uint64_t writes = b.disk.writes;
    if (l->open() != CardState::Ready || !(look(*l) == now)) bad(8, "a second start gives another state");
    if (b.disk.writes != writes) bad(8, "a second start writes again");
    auto again = l->record(b.now);
    if (!again) { bad(8, "cannot record any more"); return recovery; }
    if (!erased && again->number() <= given) bad(5, "number " + std::to_string(again->number()) + " again");
    if (erased && again->number() != 1) bad(5, "an erased card does not start at 1");
    int16_t piece[16];
    for (int i = 0; i < 16; i++) piece[i] = int16_t(i);
    model::Note note;
    if (!again->append(piece, 16) || !again->finish({}, note)) bad(8, "a new recording fails");
    again.reset();
    const Report last = examine(b.disk.image);
    if (!last.errors.empty() || last.lost || last.free != last.freeStated) bad(8, "damage after going on: " + (last.errors.empty() ? "lost clusters" : last.errors[0]));
    return recovery;
  }
};
}  // namespace

Result cutEverywhere(const Scenario& s, const Options& o) {
  Result result;
  result.name = s.name;
  const sim::Image before = s.before();
  std::vector<sim::Write> log;
  Board b(before);
  auto l = services::makeLibrary(b);
  if (!s.run) b.disk.log = &log;
  const bool good = l->open() == CardState::Ready;
  const View start = look(*l);
  if (!good || (s.run ? b.disk.writes != 0 : start.notes.empty())) { result.failures[0]++, result.examples.push_back("bad starting card"); return result; }
  b.disk.log = &log;
  const uint64_t base = s.run ? b.disk.writes : 0;
  Script script(b, *l, log);
  if (s.run) s.run(script);
  result.writes = b.disk.writes - base;
  if (!script.ok || result.writes != log.size()) { result.failures[0]++, result.examples.push_back("the scenario fails without a cut"); return result; }
  b.disk.log = nullptr;
  l.reset();                                           // one library at a time: FatFs has one card
  if (o.spoil) o.spoil(log);

  Checker c{before, script, start, examine(before), result};
  sim::Image card = before;
  for (uint64_t k = 0; k <= log.size(); k++) {
    if (k) {
      const sim::Write& w = log[k - 1];
      if (o.half && k % o.every == 0 && k % o.parts == o.part) {
        // Half of the last sector, and in turn a card that lies about it. "Lost" is the state before the
        // write, which was checked as the previous cut; what matters is what had been reported finished by now.
        sim::Image torn = card;
        sim::Sector half;
        std::memcpy(half.data(), card.at(w.sector), half.size());
        std::memcpy(half.data(), w.data.data(), half.size() / 2);
        torn.set(w.sector, half.data());
        c.check(torn, k - 1, "half sector: "), result.halfWritten++;
        for (const Script::Step& step : script.steps) if (step.to == k) c.check(card, k, "lost last write: "), result.lostWrite++;
      }
      card.set(w.sector, w.data.data());
    }
    if (k % o.parts != o.part || k % o.every) continue;
    const std::vector<sim::Write> recovery = c.check(card, k, "");
    result.cuts++;
    if (!o.second) continue;
    sim::Image twice = card;
    for (size_t j = 0; j < recovery.size(); j++) {     // cut before write j+1 of the recovery; 0 is the same as above
      if (j) c.check(twice, k, "second cut after " + std::to_string(j) + ": "), result.secondCuts++;
      twice.set(recovery[j].sector, recovery[j].data.data());
    }
    if (!recovery.empty()) c.check(twice, k, "second cut at the end: "), result.secondCuts++;
  }
  return result;
}

// ---- Cards and scenarios -------------------------------------------------------------------
sim::Image cardWithNotes(int notes, const sim::Format& format) {
  sim::Image image = sim::formatFat32(format);
  addFile(image, "/DCIM/100TEST/picture one.jpg", text("picture", 1, 70000));
  addFile(image, "/shopping list.txt", text("list", 1, 900));
  Board b(std::move(image));
  auto l = services::makeLibrary(b);
  l->open();
  std::vector<int16_t> sound(32000);
  for (int i = 1; i <= notes; i++) {
    b.now += 3600;
    for (size_t k = 0; k < sound.size(); k++) sound[k] = soundAt(uint32_t(k) + uint32_t(i) * 77777);
    auto r = l->record(b.now);
    model::Note n;
    r->append(sound.data(), sound.size());
    r->finish(i % 3 ? std::vector<uint32_t>{} : std::vector<uint32_t>{300, 1500}, n);
    if (i % 4 == 0) continue;
    l->writeText(n.number, Part::Text, text("transcript", i, size_t(300 * i % 9000)));
    l->writeText(n.number, Part::Insights, text("insights", i, 1200));
    l->find(n.number, n);
    n.title = "Invented note " + std::to_string(i), n.category = "idea";
    l->update(n);
  }
  if (notes) {
    l->saveBlob(kPrivate[0], text("page", 1, 5000)), l->saveBlob(kPrivate[2], text("battery", 1, 700));
    const std::string png = text("shot", 1, 2600);
    l->saveScreenshot("screenshot-0001-home.png", reinterpret_cast<const uint8_t*>(png.data()), png.size());
  }
  while (l->tidy()) {}                                 // the free space is counted: a settled card
  l->close();
  return b.disk.image;
}

// The most divided card: a cluster is one sector, so that every file is long and touches many places.
sim::Image smallClusters(double seconds) {
  sim::Image image = cardWithNotes(2, {.megabytes = 48, .sectorsPerCluster = 1});
  Board b(std::move(image));
  auto l = services::makeLibrary(b);
  l->open();
  std::vector<int16_t> sound(size_t(seconds * 16000));
  for (size_t k = 0; k < sound.size(); k++) sound[k] = soundAt(uint32_t(k));
  if (!sound.empty()) {
    auto r = l->record(b.now);
    model::Note n;
    r->append(sound.data(), sound.size()), r->finish({}, n);
  }
  while (l->tidy()) {}
  l->close();
  return b.disk.image;
}

std::vector<Scenario> scenarios() {
  const auto card = [](int notes) { return [notes] { static std::map<int, sim::Image> made; auto it = made.find(notes); return it != made.end() ? it->second : made[notes] = cardWithNotes(notes); }; };
  std::vector<Scenario> all;
  all.push_back({"save_note_0_earlier", card(0), [](Script& s) { s.record(2.1); }});
  all.push_back({"save_note_1_earlier", card(1), [](Script& s) { s.record(2.1); }});
  all.push_back({"save_note_50_earlier", card(50), [](Script& s) { s.record(2.1); }});
  all.push_back({"save_note_with_moments", card(3), [](Script& s) { s.record(6.4, {1000, 2000, 5100}); }});
  all.push_back({"record_23_s", card(3), [](Script& s) { s.record(23, {900, 20000}); }});
  all.push_back({"record_23_s_own_checkpoints", card(1), [](Script& s) { s.record(23, {}, false); }});
  all.push_back({"delete_one", card(6), [](Script& s) {
    for (uint32_t n : {3u, 6u}) s.step(Kind::Atomic, [&s, n] { return s.library.remove(n) == services::Removal::Done; });
  }});
  all.push_back({"delete_last_of_all", card(1), [](Script& s) { s.step(Kind::Atomic, [&s] { return s.library.remove(1) == services::Removal::Done; }); }});
  all.push_back({"delete_all", card(50), [](Script& s) { s.step(Kind::RemoveAll, [&s] { return s.library.removeAll() == services::Removal::Done; }); }});
  all.push_back({"reset_with_erase", card(12), [](Script& s) { s.step(Kind::Erase, [&s] { return s.library.eraseEverything(); }); }});
  struct { const char* name; Part part; } parts[] = {{"replace_transcript", Part::Text}, {"replace_formatted", Part::Formatted}, {"replace_insights", Part::Insights}, {"replace_moments", Part::Moments}, {"replace_compact", Part::Compact}};
  for (const auto& p : parts) {
    all.push_back({p.name, card(6), [part = p.part](Script& s) {
      for (int round = 0; round < 3; round++) {
        s.step(Kind::Atomic, [&s, part, round] { return s.library.writeText(5, part, text("new", round, size_t(200 + 7000 * round))); });
      }
    }});
  }
  all.push_back({"replace_state_title_waveform", card(6), [](Script& s) {
    for (int round = 0; round < 3; round++) s.step(Kind::Atomic, [&s, round] {
      model::Note n;
      if (!s.library.find(2, n)) return false;
      n.text = model::TextState(1 + round), n.attempts++, n.retryAt = 1900000000 + round, n.title += "x", n.wave[round] ^= 5;
      return s.library.update(n);
    });
  }});
  all.push_back({"screenshots", card(3), [](Script& s) {
    for (int round = 2; round < 5; round++) s.step(Kind::Atomic, [&s, round] {
      const std::string png = text("shot", round, size_t(1000 * round));
      return s.library.saveScreenshot("screenshot-000" + std::to_string(round / 2 * 2) + "-20300102-0304-home.png", reinterpret_cast<const uint8_t*>(png.data()), png.size());
    });
    s.step(Kind::Atomic, [&s] { return s.library.nextScreenshot() == 5; });
  }});
  for (const char* name : kPrivate) all.push_back({"private_" + std::string(name), card(3), [name](Script& s) {
    for (int round = 0; round < 3; round++) s.step(Kind::Atomic, [&s, name, round] { return s.library.saveBlob(name, text("private", round, size_t(100 + 9000 * round))); });
  }});
  // The list is lost, in different ways. Starting on such a card is cut everywhere.
  const auto without = [card](std::vector<const char*> files) {
    return [card, files] { sim::Image i = card(12)(); for (const char* f : files) removeFile(i, std::string("/RECORDER/DATA/") + f); return i; };
  };
  all.push_back({"rebuild_list_with_damaged_counters", [card] {
    sim::Image i = card(12)();
    for (const char* f : {"STATE1.DAT", "STATE2.DAT", "ALIVE.DAT"}) damageFile(i, std::string("/RECORDER/DATA/") + f, 40);
    return i;
  }, nullptr});
  all.push_back({"rebuild_list_without_counters", without({"STATE1.DAT", "STATE2.DAT", "ALIVE.DAT"}), nullptr});
  all.push_back({"rebuild_list_without_rows", without({"N00000/ROWS.DAT"}), nullptr});
  all.push_back({"rebuild_list_without_anything", without({"STATE1.DAT", "STATE2.DAT", "ALIVE.DAT", "N00000/ROWS.DAT"}), nullptr});
  all.push_back({"small_clusters_record_12_s", [] { return smallClusters(0); }, [](Script& s) { s.record(12, {500}); }});
  all.push_back({"small_clusters_delete_70_s", [] { return smallClusters(70); }, [](Script& s) { s.step(Kind::Atomic, [&s] { return s.library.remove(3) == services::Removal::Done; }); }});
  all.push_back({"small_clusters_erase_70_s", [] { return smallClusters(70); }, [](Script& s) { s.step(Kind::Erase, [&s] { return s.library.eraseEverything(); }); }});
  all.push_back({"replace_long_text", card(3), [](Script& s) {
    for (size_t size : {150000u, 90000u}) s.step(Kind::Atomic, [&s, size] { return s.library.writeText(2, Part::Formatted, text("long", 1, size)); });
  }});
  return all;
}

}  // namespace cardtest
