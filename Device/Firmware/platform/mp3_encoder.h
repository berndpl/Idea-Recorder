// The one connection point for an optional MP3 encoder (spec 6.8, REQ-ENC-3). An encoder folder implements
// encodeMp3(); nothing else in the project knows the encoder. Use it only if hasMp3Encoder() is true: a standard build
// has no implementation.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>

#include "platform/build.h"

namespace platform {

struct Mp3Job {
  int sampleRate = 16000;                                     // mono, 16 bit
  uint32_t samples = 0;                                       // in the whole recording
  std::function<int(int16_t* to, int count)> read;            // samples delivered, 0 at the end, -1 on an error
  std::function<bool(const uint8_t* data, size_t size)> write;
  std::function<bool(int percent)> progress;                  // false: stop (a recording needs the device)
};
// After anything but Done the caller deletes the unfinished file; the original recording stays (REQ-ENC-5).
enum class Mp3Result : uint8_t { Done, Cancelled, NoMemory, Failed };

Mp3Result encodeMp3(const Mp3Job& job);                       // blocks; called on a low-priority task

constexpr bool hasMp3Encoder() { return std::string_view(mp3Encoder()) != "not included"; }

}  // namespace platform
