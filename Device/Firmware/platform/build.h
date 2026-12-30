// What kind of image this is. Set by the build (firmware/CMakeLists.txt, tests/CMakeLists.txt), the same for all boards.
#pragma once

#ifndef RECORDER_VERSION
#define RECORDER_VERSION "0.0.0"
#endif
#ifndef RECORDER_MP3_ENCODER
#define RECORDER_MP3_ENCODER "not included"
#endif

namespace platform {

// A development image has diagnostics and must say so on its start screen (spec 6.6).
constexpr bool developmentBuild() {
#ifdef RECORDER_DEVELOPMENT
  return true;
#else
  return false;
#endif
}
constexpr const char* version() { return RECORDER_VERSION; }
constexpr const char* mp3Encoder() { return RECORDER_MP3_ENCODER; }   // name and version, or "not included" (REQ-ENC-6)

}  // namespace platform
