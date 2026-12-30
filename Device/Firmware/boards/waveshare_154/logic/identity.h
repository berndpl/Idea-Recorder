// The names and numbers by which the Ideas app finds a Recorder (spec 5.2 and 5.7), and a different set for the
// development image, so that the app never collects invented notes (R-DEV-3). The app searches by Bonjour service type
// and by Bluetooth service number, and checks the start of the name. All three differ.
#pragma once
#include <array>
#include <string>
#include <string_view>

#include "platform/build.h"
#include "platform/platform.h"

namespace w154 {

struct Identity {
  const char* name;                       // every announced name starts with this
  const char* bonjourType;
  std::array<uint8_t, 16> service;        // as written, highest byte first
};
constexpr Identity kPublic{"Ideas Recorder", "_ideas",
    {0xC3, 0xCF, 0xF7, 0xA9, 0xDC, 0xF0, 0x40, 0x1E, 0x86, 0x9A, 0xE3, 0xE8, 0x98, 0xF3, 0xE5, 0xE6}};
constexpr Identity kTest{"RecDev", "_recdev",       // random number, made for this project
    {0x5E, 0x1D, 0x40, 0xA9, 0x2B, 0x77, 0x4C, 0x0A, 0x9D, 0x31, 0x6F, 0x04, 0xB8, 0x52, 0xC7, 0x1E}};
constexpr const Identity& identity() { return platform::developmentBuild() ? kTest : kPublic; }

// The service number with another last byte in its first group: AA to AF.
constexpr std::array<uint8_t, 16> characteristicNumber(const Identity& id, platform::Characteristic c) {
  auto n = id.service;
  n[3] = uint8_t(0xAA + int(c));
  return n;
}
// The name the application chose, with its fixed start replaced where needed.
inline std::string announcedName(const Identity& id, std::string_view name) {
  const std::string_view usual = kPublic.name;
  if (name.substr(0, usual.size()) == usual) name.remove_prefix(usual.size());
  else if (!name.empty()) return std::string(id.name) + " " + std::string(name);
  return std::string(id.name) + std::string(name);
}

}  // namespace w154
