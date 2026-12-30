// Cuts a WAV of any length into complete WAV files of about three minutes, at quiet points (REQ-ONL-2).
// Reads the recording through a small buffer; never holds it in memory.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "core/net/transport.h"

namespace online {

constexpr uint32_t kRate = 16000, kSecond = kRate;
// Up to 4 minutes in one piece (7.7 MB); longer ones in parts of 3 minutes, give or take 15 s to find a quiet
// point. The provider was seen to drop uploads that take about 90 s (spec E83).
constexpr uint32_t kWhole = 240 * kSecond, kPart = 180 * kSecond, kReach = 15 * kSecond;
constexpr uint32_t kWaveHeader = 44;

struct Span { uint32_t from = 0, count = 0; };   // samples
struct Wave { uint32_t offset = 0, samples = 0; };

// Finds the sound data of a 16 kHz, 16 bit, mono WAV. A length that runs past the file is shortened.
bool readWave(net::Source& s, Wave& out);
std::string waveHeader(uint32_t samples);

int partsOf(uint32_t samples);                   // an estimate for time limits, exact to one
// The part that begins at `from`. Depends on the recording only, so a retry finds the same parts.
// False if the recording could not be read or `cancelled` said so.
bool nextPart(net::Source& s, const Wave& w, uint32_t from, uint8_t* buffer, size_t size, const std::function<bool()>& cancelled, Span& out);

// Joins the texts in order: with a space, or without one between Japanese or Chinese characters.
std::string joinTexts(const std::vector<std::string>& texts);
std::string trimmed(std::string_view s);

}  // namespace online
