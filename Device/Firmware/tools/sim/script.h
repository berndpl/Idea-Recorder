// The simulator's small language: one command per line, the same for the terminal, a file and the journeys.
#pragma once
#include <functional>
#include <string>

#include "tests/device/kit.h"

namespace script {

struct Result { bool ok = true; std::string text = {}; bool answer = false; };  // answer: text is worth printing
class Runner {
 public:
  Runner(kit::Kit& k, std::string shots) : k_(k), shots_(std::move(shots)) {}
  Result obey(const std::string& line);
  static const char* help();
  std::function<void(const std::string& name)> onShot;
 private:
  Result run(const std::string& line);
  kit::Kit& k_;
  std::string shots_;
  // What may not change when a press has no effect: pictures, sounds, light, the card and the radio.
  struct Marks { size_t frames, sounds, light, card, wifi; };
  Marks marks();
  Marks before_{};
  bool frozen_ = false;
  std::vector<sim::AccessPoint> points_;
};

}  // namespace script
