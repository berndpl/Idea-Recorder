// The packets of the Bluetooth transfer (X-BLE-4 to X-BLE-7), as bytes. No state: services/ble_link.cpp does the sending.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ble {

constexpr size_t kMaxCommand = 63, kMaxPacket = 512;
constexpr size_t kDataHead = 5;                     // 'D' and the offset

enum class Verb : uint8_t { Bad, List, Text, Get, Delete, Stop };
// ADPCM is optional in the contract and no app asks for it, so it is not offered: `bad command`.
enum class Codec : uint8_t { Mp3, Pcm, Best };
struct Command {
  Verb verb = Verb::Bad;
  uint32_t number = 0, offset = 0;
  Codec codec = Codec::Mp3;
  int64_t created = 0;                              // for delete; 0 stands for a note without a time
};
Command parse(std::string_view text);

struct Header {
  const char* kind = "";
  uint32_t number = 0;
  uint32_t bytes = 0;                               // of the whole item, also when starting in the middle
  uint32_t samples = 0, rate = 0, start = 0;
};
// At most `room` bytes. A header cannot be split, and with the smallest packets (20 bytes) the full one of a
// recording does not fit. Then the samples and the rate, which the WAV repeats, are sent as 0. If even that is
// too long the result is empty and the caller has to refuse. Phones and Macs ask for larger packets at once.
std::string header(const Header& h, size_t room);
std::string dataHead(uint32_t offset);
std::string done();
std::string error(std::string_view reason);

std::string listLine(uint32_t number, uint32_t wavBytes, int64_t created, bool hasText);

}  // namespace ble
