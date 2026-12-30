// The one sound file format of the device: 16-bit PCM, mono, 16 kHz (REQ-REC-1).
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

namespace audio {

constexpr int kRate = 16000;
constexpr size_t kWavHeader = 44;

std::array<uint8_t, kWavHeader> wavHeader(uint32_t samples);

struct WavData { uint32_t offset, samples; };
// Reads exactly `size` bytes at an offset, or returns false.
using ReadAt = std::function<bool(uint32_t offset, void* data, size_t size)>;
// Finds the sound in a file. Empty for anything this device did not write in full: another format, a damaged
// header, no sound, or less sound than the header promises. Extra chunks before the sound are skipped.
std::optional<WavData> parseWav(uint32_t fileSize, const ReadAt& readAt);

}  // namespace audio
