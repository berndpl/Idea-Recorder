// A small part of the power cuts; tests/faults runs all of them. Here every scenario is cut at some points,
// the short ones everywhere, and the method itself is tested.
#include <cstdio>
#include <cstring>

#include "tests/check.h"
#include "tests/support/cuts.h"

using namespace cardtest;

namespace {
void report(const Result& r) {
  for (const auto& e : r.examples) std::printf("  %s: %s\n", r.name.c_str(), e.c_str());
}
const Scenario& named(const char* name) {
  static const std::vector<Scenario> all = scenarios();
  for (const Scenario& s : all) if (s.name == name) return s;
  std::abort();
}
}  // namespace

TEST(AC_REC_8_AC_REC_9_power_cuts_some_points_of_every_scenario) {
  for (const Scenario& s : scenarios()) {
    const Result r = cutEverywhere(s, {.second = false, .every = 17});
    CHECK_EQ(r.failed(), 0u);
    CHECK(r.cuts >= 1 && r.cuts == r.writes / 17 + 1);
    report(r);
  }
}
TEST(REQ_STO_2_power_cuts_everywhere_and_twice_for_short_scenarios) {
  for (const char* name : {"delete_one", "replace_transcript", "replace_state_title_waveform", "screenshots", "reset_with_erase", "rebuild_list_without_counters"}) {
    const Result r = cutEverywhere(named(name));
    CHECK_EQ(r.failed(), 0u);
    CHECK_EQ(r.cuts, r.writes + 1);
    CHECK(r.secondCuts > 0);
    report(r);
  }
}
// The states built from the log are those that a card really has when it dies at that write.
TEST(FAULTS_built_states_equal_real_cuts) {
  const sim::Image card = cardWithNotes(3);
  const auto work = [](Board& b, std::vector<sim::Write>& log) {
    auto l = services::makeLibrary(b);
    l->open();
    Script s(b, *l, log);
    if (auto r = l->record(b.now)) {
      std::vector<int16_t> sound(48000, 7);
      model::Note n;
      if (r->append(sound.data(), sound.size())) r->finish({10}, n);
    }
    l->remove(2);
  };
  std::vector<sim::Write> log;
  {
    Board b(card);
    b.disk.log = &log;
    work(b, log);
  }
  sim::Image built = card;
  for (size_t k = 0; k < log.size(); k++) {
    for (auto last : {sim::Card::Last::Whole, sim::Card::Last::Half, sim::Card::Last::Lost}) {
      sim::Image want = built;
      sim::Sector s;
      std::memcpy(s.data(), built.at(log[k].sector), s.size());
      if (last != sim::Card::Last::Lost) std::memcpy(s.data(), log[k].data.data(), last == sim::Card::Last::Half ? 256 : 512);
      want.set(log[k].sector, s.data());
      std::vector<sim::Write> none;
      Board b(card);
      b.disk.cutAfter = int64_t(k) + 1, b.disk.last = last;
      work(b, none);
      const bool same = b.disk.image.same(want);
      CHECK(same);
      if (!same) return;
    }
    built.set(log[k].sector, log[k].data.data());
  }
  CHECK(log.size() > 200);
}
// The checks must notice when something is wrong: without its journal the library would lose data.
TEST(FAULTS_the_checks_notice_a_broken_journal) {
  Options o{.second = false, .half = false};
  o.spoil = [](std::vector<sim::Write>& log) {
    for (sim::Write& w : log) if (!std::memcmp(w.data.data(), "JRN1", 4)) w.data = {};
  };
  for (const char* name : {"delete_one", "replace_transcript", "delete_all"}) CHECK(cutEverywhere(named(name), o).failed() > 0);
  // And when sound that was finished changes, or a cluster is lost.
  o.spoil = [](std::vector<sim::Write>& log) { for (sim::Write& w : log) if (!std::memcmp(w.data.data(), "KPT1", 4)) w.data[100] ^= 1; };
  CHECK(cutEverywhere(named("delete_one"), o).failed() > 0);
}
