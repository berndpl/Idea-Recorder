// A whole Recorder for tests: the application on the simulated board, with hands, a console and invented notes.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "app/app.h"
#include "boards/sim/board.h"
#include "core/model/settings.h"
#include "services/library.h"

namespace kit {

constexpr int64_t kNow = 1908085260;                 // Wednesday 2030-06-19 07:41 UTC, 09:41 in the invented zone

struct NoteSpec {
  std::string title, text;                           // no text: not transcribed
  int seconds = 42;
  int64_t age = 0;                                   // seconds before kNow; -1: made without a clock
  bool insights = false;
  model::TextState state = model::TextState::Done;   // without text: Done stands for not transcribed yet
  std::string formatted = {};
  uint32_t formattedCost = 0;                        // billionths of a US dollar
};
model::Settings plain();                             // setup D of the rubric: the first choice of every row
void owner(model::Settings& s);                       // setup O of the rubric: the owner's own settings
std::vector<NoteSpec> notes(int count);              // the usual invented mix, newest first
std::vector<NoteSpec> library();                     // library "L" of the rubric: every kind of note once, 26 in all
// A card with these notes, made by the product's own library.
sim::Image card(const std::vector<NoteSpec>& notes, const sim::Format& format = {});

class Kit {
 public:
  explicit Kit(int notes = 0, const std::function<void(model::Settings&)>& settings = {}, bool real = false);
  explicit Kit(const std::vector<NoteSpec>& notes, const std::function<void(model::Settings&)>& settings = {}, bool real = false);
  void set(const std::function<void(model::Settings&)>& settings);   // only while off
  bool on(int64_t limitMs = 8000);                   // power on and wait for the first picture
  void network(const std::string& name, const std::string& password, bool inRange = true, const std::string& real = {}, bool silent = false);  // saved, and in the air
  void key(const std::string& key);                  // an invented API key, saved before the start
  void zone();                                       // the invented owner lives in Berlin's zone
  // An Ideas app that was paired before comes into reach, or leaves. Needs real milliseconds: it is a real socket.
  bool phone(bool here);
  bool phoneSends(char type, const std::string& rest);   // a frame of the simulated radio, see boards/sim/bluetooth.h
  ~Kit();
  bool settle(int64_t limitMs = 15000);              // until nothing more is to be drawn

  // Buttons by role, in the portrait orientation: Select is the upper one.
  void select(int64_t holdMs = 60) { d.press(select_, holdMs); }
  void other(int64_t holdMs = 60) { d.press(!select_, holdMs); }
  void twice(bool isSelect);
  void both(int64_t holdMs);
  std::string ask(const std::string& line);          // a console command
  int value(const std::string& name);                // of STATUS?, -999 if absent
  gfx::Canvas glass();                               // upright, as the user sees it
  bool lower(bool isSelect) const { return isSelect ? select_ : !select_; }
  void flip() { select_ = !select_; }

  struct Port final : app::Console {
    void attach(std::function<std::string(std::string_view)> h) override;
    std::function<std::string(std::string_view)> handler;
    platform::Tasks* tasks = nullptr;
    std::mutex m;
    std::vector<std::string> in, out, fromTerminal;
    std::function<void(const std::string&)> toTerminal;
    std::atomic<int> asked{-1};                      // the self-test waits for: 1 the upper, 0 the lower button
  } port;
  app::Options options;
  bool selftest = false;                             // the self-test's image instead of the application
  sim::Device d;
  std::vector<sim::AccessPoint> air_;

 private:
  int phone_ = -1;
  bool select_ = false;                              // is Select the lower button?
};

bool breakPart(sim::Device& d, const std::string& part);   // a part as named by the self-test; false: unknown
bool savePicture(const gfx::Canvas& c, const std::string& path);   // PNG

}  // namespace kit
