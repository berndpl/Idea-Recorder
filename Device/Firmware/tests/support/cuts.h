// Power cuts at every sector write of a scenario.
//
// The scenario runs once while the simulated card logs every sector. The card after a cut at write k is then
// the starting card plus the first k logged sectors: nothing cached can survive, and every point is tested.
// After each cut the library starts from nothing on that card, and the result is checked by rules I1 to I8 of
// the rubric with the readers of card_check.cpp. The writes of that recovery are logged too, and cut again.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "services/library.h"
#include "tests/support/card_board.h"
#include "tests/support/card_check.h"

namespace cardtest {

int16_t soundAt(uint32_t sample);                      // invented sound; no two stretches are alike

// What a user could see of a library.
struct View {
  std::map<uint32_t, std::string> notes;               // everything of a note but its sound, as text
  std::string rest;                                    // screenshots, private files
  std::string sizes;                                   // kept totals
  bool operator==(const View&) const = default;
};
View look(services::Library& library);

enum class Kind : uint8_t {
  Atomic,        // before or after, nothing else
  Recording,     // may also be an interrupted recording
  RemoveAll,     // each note is before or gone
  Erase,         // before, or everything gone after the next start
};
class Script {
 public:
  Script(Board& b, services::Library& l, std::vector<sim::Write>& log) : board(b), library(l), log_(log) {}
  Board& board;
  services::Library& library;
  // One operation after which the state is noted. Its result must be true.
  void step(Kind kind, const std::function<bool()>& run);
  // Records `seconds` of sound in pieces of 100 ms, with a checkpoint as the application does.
  void record(double seconds, const std::vector<uint32_t>& moments = {}, bool byCaller = true);

  struct Step { Kind kind; size_t from, to; View after; uint32_t number = 0, samples = 0; };
  struct Fed { size_t writes; uint32_t samples; };     // sound handed over before this many writes
  std::vector<Step> steps;
  std::vector<Fed> fed;
  std::vector<std::pair<size_t, uint32_t>> given;      // numbers handed out, and when
  bool ok = true;

 private:
  std::vector<sim::Write>& log_;
};
struct Scenario {
  std::string name;
  std::function<sim::Image()> before;
  std::function<void(Script&)> run;                    // empty: starting on a damaged card is what is cut
};
struct Result {
  std::string name;
  uint64_t writes = 0, cuts = 0, secondCuts = 0, halfWritten = 0, lostWrite = 0;
  uint64_t failures[9] = {};                           // by rule; 0: the scenario itself
  uint32_t mostLost = 0, mostRecovery = 0;
  std::vector<std::string> examples;
  uint64_t failed() const { uint64_t n = 0; for (uint64_t f : failures) n += f; return n; }
};
struct Options {
  bool second = true, half = true;
  uint32_t part = 0, parts = 1;                        // share the cuts between processes
  std::function<void(std::vector<sim::Write>&)> spoil; // to prove that the checks notice something
  uint32_t every = 1;                                  // for the short run inside `tests` only; `faults` uses 1
};
Result cutEverywhere(const Scenario& s, const Options& o = {});

sim::Image cardWithNotes(int notes, const sim::Format& format = {});   // also holds files of other makers
std::vector<Scenario> scenarios();                     // S5-01 to S5-04

}  // namespace cardtest
