// The only file that names the provider, its models and their prices (REQ-ONL-7).
//
// Checked on 2026-12-23 against the provider's public documentation:
//   https://developers.openai.com/api/docs/guides/speech-to-text   gpt-transcribe is the recommended model;
//       file limit 25 MB; `languages[]` instead of `language`; response_format json
//   https://developers.openai.com/api/docs/models/gpt-6-luna       smallest text model; Structured Outputs,
//       /v1/responses, reasoning effort "none" to "max"; prices below
//   https://developers.openai.com/api/docs/deprecations            neither model is listed as ending. The former
//       transcription models (gpt-4o-transcribe and relatives, whisper-1) end on 2027-02-26.
// Check the last page again before each release.
#pragma once
#include <cstdint>

namespace online {

constexpr char kProviderHost[] = "api.openai.com";

constexpr char kTranscribeModel[] = "gpt-transcribe";
constexpr char kInsightsModel[] = "gpt-6-luna";
constexpr char kFormatModel[] = "gpt-6-luna";

// US dollars per million tokens of the text model, for the estimate shown in Ideas.
constexpr double kTextInputPrice = 0.10, kTextOutputPrice = 0.50;

constexpr uint32_t kUploadLimit = 25'000'000;  // bytes per file

}  // namespace online
