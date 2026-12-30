// Answers to the services. Called from their tasks: only reads shared values under the lock, or leaves a message.
#include "app/application.h"
#include "core/online/models.h"
#include "core/radio/stations.h"

namespace app {

using platform::Lock;

std::vector<std::string> Application::stations() {
  std::vector<std::string> v;
  for (const auto& s : radio::kStation) v.emplace_back(s.name);
  return v;
}
int Application::station() {
  Lock hold(*lock_);
  return shared_.station < radio::kStations ? shared_.station : 0;
}
bool Application::setStation(int position) {
  if (position < 0 || position >= radio::kStations) return false;
  if (!change([&](model::Settings& s) { s.station = uint8_t(position); })) return false;
  post([this, position] {
    s_.station = uint8_t(position), dirty_ = true;
    if (place_ == Place::Radio && !radioWaits_) playRadio();
  });
  return true;
}
std::string Application::perspective() {
  Lock hold(*lock_);
  return shared_.perspective;
}
bool Application::setPerspective(std::string_view id) {
  const std::string value(id);
  if (!change([&](model::Settings& s) { s.perspective = value; })) return false;
  post([this, value] { s_.perspective = value; });
  return true;
}
model::Language Application::language() {
  Lock hold(*lock_);
  return shared_.language;
}
bool Application::setLanguage(model::Language language) {
  if (!change([&](model::Settings& s) { s.language = language; })) return false;
  post([this, language] { s_.language = language, rowsPage_ = -1, dirty_ = true; });
  return true;
}

services::KeyState Application::key() {
  Lock hold(*lock_);
  return keyState_;
}
bool Application::setKey(std::string_view key) {
  const std::string value(key);
  if (value.empty()) {
    // The consent goes first: a cut between the two leaves a key that asks again, never consent without a question.
    if (!change([](model::Settings& s) { s.consent = model::Consent::Unasked; })) return false;
    post([this] { s_.consent = model::Consent::Unasked, dirty_ = true; });
    if (!board_.store().remove("key")) return false;
  } else if (!board_.store().set("key", value)) {
    return false;
  }
  bool agreed;
  {
    Lock hold(*lock_);
    key_ = value;
    keyState_ = {};
    if (!value.empty()) keyState_.configured = true, keyState_.hint = value.substr(value.size() - std::min<size_t>(4, value.size()));
    agreed = shared_.consent == model::Consent::Yes;
  }
  if (!value.empty() && agreed) online_.keySaved();
  online_.changed();
  post([this, value] {
    onlineProblem_ = {}, dirty_ = true;
    if (!value.empty()) askedNow_ = false;                          // a new key: ask when Home is idle (REQ-PRV-7)
  });
  return true;
}
services::KeyCheck Application::checkKey() {
  {
    Lock hold(*lock_);
    if (!keyState_.configured) return services::KeyCheck::NoKey;
    if (keyState_.checking) return services::KeyCheck::Busy;
    keyState_.checking = true;
  }
  online_.checkKey();
  return services::KeyCheck::Started;
}

bool Application::makesInsights(const model::Note& note) {
  if (note.insights) return true;
  if (note.attempts == online::kGivenUp) return false;            // given up (services/online.cpp)
  Lock hold(*lock_);
  return shared_.consent == model::Consent::Yes && keyState_.configured && note.text != model::TextState::NoSpeech && note.text != model::TextState::Failed;
}
services::Origin Application::origin(const model::Note& note) {
  services::Origin o;
  if (note.text != model::TextState::Done) return o;
  o.model = online::kTranscribeModel;
  if (note.language != "und") o.languages = note.language;
  o.translated = note.translated();
  if (note.formatted) {                              // an empty file marks a text that was too long to format
    std::string none;
    if (library_->readText(note.number, services::Part::Formatted, none, 0)) o.skipped = "The transcript is too long to format.";
    else o.formattedBy = online::kFormatModel;
    if (note.formattedCost && o.skipped.empty()) o.formattedCost = note.formattedCost / 1e9;
  }
  return o;
}
bool Application::inUse(uint32_t number, bool release) {
  if (playing_ == number) return true;
  if (release) compact_.forget(number);
  if (online_.current() != number) return false;
  if (release) online_.forget(number);
  return true;
}
void Application::sync(services::SyncEvent event, uint32_t number) {
  post([this, event, number] { onSync(event, number); });
}

model::Consent Application::consent() {
  Lock hold(*lock_);
  return shared_.consent;
}
std::string Application::apiKey() {
  Lock hold(*lock_);
  return key_;
}
bool Application::joined() { return connection_.state().up; }
bool Application::connect() {
  if (joined()) return true;
  if (!connection_.state().saved || !allowed()) return false;
  connection_.tryNow();
  bool began = false;
  for (int i = 0; i < 350; i++) {                    // a scan and a join end within 35 s
    board_.tasks().sleep(100);
    const auto s = connection_.state();
    if (s.up) return true;
    if (!allowed()) return false;
    began = began || s.joining;
    if (began ? !s.joining : i > 30) return false;
  }
  return false;
}
bool Application::allowed() { return !connectOpen_ && !clearing_ && !low_ && !capturing_ && !resting_; }
int64_t Application::idleMs() {
  const int64_t last = lastPress_;
  return last < 0 ? 24 * 3600 * 1000 : board_.clock().ms() - last;
}
void Application::event(const services::OnlineEvent& e) {
  post([this, e] { onOnline(e); });
}

void Application::radio(services::RadioState state, const std::string& title) {
  post([this, state, title] {
    if (radioState_ == state && radioTitle_ == title) return;
    radioState_ = state, radioTitle_ = title;
    dirty_ = dirty_ || place_ == Place::Radio;
  });
}
bool Application::cueing() {
  if (const auto cue = speaker_.radioCue()) {
    Lock hold(*lock_);
    radioCue_ = sound::CueStream(*cue, shared_.theme, shared_.volume, 24000);
  }
  return !radioCue_.done();
}

void Application::mix(int16_t* samples, size_t count) {
  if (!radioCue_.done()) radioCue_.mix(samples, count);
}

}  // namespace app
