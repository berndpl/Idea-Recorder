// The provider's requests and replies. The only code that knows their form; models.h names host and models.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/model/note.h"
#include "core/model/settings.h"
#include "core/net/http_client.h"
#include "core/online/split.h"

namespace online {

enum class Problem : uint8_t {
  None,
  Offline,      // no connection, or it was cut
  Busy,         // too many requests, a fault on the provider's side, or no answer in time
  KeyRejected,  // stop until a new key is saved
  NoCredit,
  ModelGone,    // permanent until an update (REQ-ONL-7)
  Refused,      // the provider will not process this recording or text: permanent
  Broken,       // the answer makes no sense, or is too large
  Cancelled,
  Unreadable,   // the recording could not be read from the card: permanent
  NotStored,    // the result could not be written to the card
};
bool permanent(Problem p);

constexpr size_t kInsightsBytes = 6'000, kFormatBytes = 24'000;

// One recording, or a part of it, as a form upload: read from the card while it is sent.
class AudioUpload : public net::Source {
 public:
  AudioUpload(net::Source& wave, const Wave& w, const Span& span, model::Language first);
  AudioUpload(net::Source& mp3, model::Language first);     // a whole MP3 copy (REQ-ONL-2)
  uint32_t size() const override { return uint32_t(head_.size() + tail_.size()) + bytes_; }
  int read(uint32_t offset, void* data, size_t size) override;
  static std::string contentType();
 private:
  void form(model::Language first, const char* file, const char* type);
  net::Source& source_;
  std::string head_, tail_;
  uint32_t from_, bytes_;
};

net::Request transcriptionRequest(const std::string& key, net::Source& body);
struct Transcription { std::string text; std::vector<std::string> languages; };
Problem readTranscription(std::string_view reply, Transcription& out);
bool wordless(std::string_view text);                       // nothing but spaces and punctuation

// The body is separate because a Request only points to it.
// `first` is the language for notes in neither German nor English. The insights say which language the note is in.
std::string insightsBody(std::string_view transcript, std::string_view perspective, model::Language first);
std::string formatBody(std::string_view transcript);        // only for up to kFormatBytes
std::string translationBody(std::string_view transcript, model::Language into);  // the same; read with readFormatReply
net::Request textRequest(const std::string& key, net::Source& body);
Problem readInsightsReply(std::string_view reply, std::string_view perspective, model::Insights& out);
Problem readFormatReply(std::string_view reply, std::string& markdown, double& cost);  // cost in US dollars

// Asks about the transcription model: free of charge, sends nothing of a note, proves key and model at once.
// https://developers.openai.com/api/reference/resources/models/methods/retrieve (2026-12-23)
net::Request keyCheckRequest(const std::string& key);

Problem problemOf(net::Fault fault, int status, std::string_view body);

}  // namespace online
