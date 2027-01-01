#include "app/application.h"

#include <algorithm>
#include <climits>

#include "core/radio/stations.h"
#include "core/text/text.h"
#include "core/ui/format.h"
#include "platform/build.h"

namespace app {

using platform::Lock;
using services::Recorder;
using ui::S;
using ui::tr;

namespace {
constexpr int64_t kPowerMs = 250, kLevelMs = 5000, kLowMs = 60 * 1000, kCardMs = 1500, kUnsafeMs = 2000;
constexpr int64_t kTidyMs = 3000;                  // how soon a card pulled out while idle is noticed

// The one place that knows whether this build has an MP3 encoder (REQ-ENC-3).
services::Compact::Encoder encoder() {
  if constexpr (platform::hasMp3Encoder()) return platform::encodeMp3;
  else return {};
}

// The name in Bluetooth and Bonjour ends in random letters, made once and again after a reset (W-6).
std::string nameOf(platform::Board& board, const std::string& start) {
  std::string tail;
  if (!board.store().get("suffix", tail) || tail.size() != 4) {
    static const char letters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    tail.clear();
    for (int i = 0; i < 4; i++) tail += letters[board.random() % 32];
    board.store().set("suffix", tail);
  }
  return start + " " + tail;
}
}  // namespace

Application::Application(platform::Board& board, const Options& options)
    : board_(board), options_(options), name_(nameOf(board, options.name)),
      lock_(board.tasks().mutex()), changing_(board.tasks().mutex()), messagesLock_(board.tasks().mutex()),
      wake_(board.tasks().signal()), workWake_(board.tasks().signal()),
      card_(services::makeLibrary(board)), library_(std::make_unique<services::DemoLibrary>(board, *card_)), screen_(board),
      speaker_(board, *library_), recorder_(board, *library_, speaker_),
      device_(board, *this), connection_(board, device_, *this, options.httpPort),
      server_(board, *card_, connection_, *this, options.httpPort), link_(board, *card_, connection_, device_, *this),
      online_(board, *card_, *this),
      compact_(board, *card_, encoder(), [this] { return !capturing_ && !resting_ && !clearing_; }), radio_(board, *this) {
  std::string stored;
  if (board.store().get("settings", stored)) shared_ = model::Settings::unpack(stored);
  if (board.store().get("key", key_) && key_.size() >= 4) keyState_.configured = true, keyState_.hint = key_.substr(key_.size() - 4);
  if (!keyState_.configured) shared_.consent = model::Consent::Unasked;   // no key, no answer (REQ-PRV-8)
  s_ = shared_, hands_ = s_.orientation;
}

void run(platform::Board& board, const Options& options) {
  // Lives as long as the device is awake. On the heap, because the first task's stack is small.
  const auto application = std::make_shared<Application>(board, options);
  board.keep(application);                           // its tasks use it as long as they live
  application->run();
}

// ---- Messages and work --------------------------------------------------------

void Application::post(std::function<void()> message) {
  {
    Lock hold(*messagesLock_);
    messages_.push_back(std::move(message));
  }
  wake_->set();
}
void Application::work(std::function<void()> job) {
  working_++;
  {
    Lock hold(*messagesLock_);
    jobs_.push_back(std::move(job));
  }
  workWake_->set();
}

int64_t Application::utc() {
  int64_t t = 0;
  return board_.clock().utc(t) ? t : 0;
}

bool Application::change(const std::function<void(model::Settings&)>& edit) {
  Lock one(*changing_);                              // one change after the other
  model::Settings next;
  { Lock hold(*lock_); next = shared_; }
  edit(next);
  // Writing to flash takes time, and the Bluetooth task may ask for a setting meanwhile: not under lock_.
  if (!board_.store().set("settings", next.pack())) return false;
  Lock hold(*lock_);
  shared_ = next;
  return true;
}

// ---- Start --------------------------------------------------------------------

void Application::run() {
  const std::string missing = board_.power().missing();
  screen_.onShown([this](const services::Screen::Report& r) {
    trace(perfEdge_, r.full ? "refresh FULL" : "refresh partial", r.end - r.start);
    if (!r.ok) board_.log("[Screen] no answer");
    wake_->set();                                    // the Undo window starts when it can be seen
  });
  screen_.start();
  board_.buttons().onEdge([this] { wake_->set(); });
  board_.light().set(false);
  if (options_.cable) options_.cable->attach([this](std::string_view line) { return cable(line); });
  if (options_.console) options_.console->attach([this](std::string_view line) { return command(line); });
  board_.log(std::string("[Start] version ") + platform::version() + (platform::developmentBuild() ? " development" : "") +
             ", MP3 encoder: " + platform::mp3Encoder());
  if (!missing.empty()) {                            // named in plain words (RD-11)
    explained_ = {S::UnsupportedTitle, S::UnsupportedBody, 0, true};
    notice_ = missing;
    place_ = Place::Unsupported;
    draw();
    for (;;) board_.tasks().sleep(60 * 1000);
  }
  start();
  loop();
}

void Application::start() {
  speaker_.choose(sound::Choices::from(s_));
  speaker_.begin([this] { wake_->set(); });
  recorder_.begin([this] { wake_->set(); });
  board_.tasks().start("work", platform::Priority::Low, 8 * 1024, [this] {
    for (;;) {
      std::function<void()> job;
      {
        Lock hold(*messagesLock_);
        if (!jobs_.empty()) job = std::move(jobs_.front()), jobs_.erase(jobs_.begin());
      }
      if (!job) { workWake_->wait(-1); continue; }
      job();
      working_--;
      wake_->set();
    }
  });
  connection_.hook({.status = [this](int peer, const std::string& text) { link_.status(peer, text); },
                    .nearby = [this] { link_.nearbyChanged(); },
                    .serve = [this](bool on) { serving_ = on; server_.serve(on && !radio_.active()); },
                    .changed = [this] { post([this] { applyConnection(); }); }});
  connection_.setSync(s_.wifiSync);

  const services::CardState card = library_->open();
  foreign_ = card == services::CardState::Foreign;
  cardReady_ = card == services::CardState::Ready || card == services::CardState::ReadOnly;
  std::string history;
  if (cardReady_ && library_->loadBlob("battery", history, 8 * 1024)) battery_.unpack(history);
  wasLow_ = battery_.low();
  readPower(true);

  std::string unfinished;
  if (board_.store().get("reset", unfinished)) {     // power failed during a reset: finish it (REQ-SEC-4)
    reset(unfinished == "card");
    return;
  }
  // Demo lasts, as it was left, until it is switched off: through sleep, so that sleeping and waking can be filmed too,
  // and through a restart.
  std::string demo;
  const platform::Wake wake = board_.power().wake();
  if (board_.store().get("demo", demo)) library_->resume(utc());
  if (wake == platform::Wake::Timer) timerWake();    // sleeps again unless a button was pressed
  if (battery_.mustRest()) place_ = Place::Charge;
  server_.start(), link_.start(), radio_.start();
  connection_.setSync(s_.wifiSync);
  online_.start();
  compact_.start();
  connection_.start();
  online_.wake();
  if (!cardReady_) place_ = Place::NoCard;
  else if (place_ != Place::Charge) enterHome();
  if (platform::developmentBuild()) say(std::string(tr(S::DevelopmentBuild, s_.language)));
  lastPress_ = now();
}

void Application::enterHome() {
  place_ = Place::Home, position_ = -1, rowsPage_ = -1, dirty_ = true;
}

// ---- The loop -------------------------------------------------------------------

void Application::loop() {
  for (;;) {
    due_ = INT64_MAX;
    edges();
    std::vector<std::function<void()>> messages;
    {
      Lock hold(*messagesLock_);
      messages.swap(messages_);
    }
    for (auto& m : messages) m();
    takeOutcome();
    timers();
    if (dirty_) draw(large_ ? services::Screen::Change::Large : services::Screen::Change::Small);
    restIfIdle();
    if (!recording_) at(recognizer_.due());          // while recording nobody asks it, and an old time would keep us awake
    for (const auto& e : injected_) at(e.ms);
    const int64_t wait = due_ - now();
    if (wait > 0) wake_->wait(due_ == INT64_MAX ? -1 : wait);
  }
}

bool Application::isSwitch(const platform::ButtonEdge& e) {
  if (e.down && hands_ != s_.orientation && !raw_[0] && !raw_[1] && e.ms - std::max(upAt_[0], upAt_[1]) > input::kDoubleSelectMs) hands_ = s_.orientation;
  return e.lower != (hands_ == model::Orientation::Down);
}

void Application::edges() {
  const auto take = [this](const platform::ButtonEdge& e) {
    if (e.down && e.ms <= 0) {                       // held since before the start: this press only woke the device
      const bool b = isSwitch(e);
      raw_[b] = true, recognizer_.edge(input::Button(b), true, e.ms), recognizer_.reset();
      return;
    }
    // The button that is uppermost in the hand is Select (REQ-BTN-1, REQ-BTN-2).
    const bool isSwitch = this->isSwitch(e);
    const int b = isSwitch;
    const bool changed = raw_[b] != e.down;
    const bool bounce = e.down && e.ms - upAt_[b] < input::kBounceMs;
    raw_[b] = e.down;
    if (!e.down) upAt_[b] = e.ms;
    if (e.down) lastPress_ = e.ms;
    if (recording_) {                                // edges count directly: nothing may delay the end
      recognizer_.edge(input::Button(b), e.down, e.ms);
      input::Gesture ignored;
      while (recognizer_.poll(ignored)) {}
      if (!changed) return;
      if (!e.down) {
        let_[b] = true;
        if (held_ && !isSwitch) recorder_.stop(Recorder::End::Released);
      } else if (!bounce && (held_ || (let_[0] && let_[1] && e.ms >= recordedAt_ + 500))) {
        if (isSwitch) {
          if (const uint32_t n = recorder_.moment(e.ms)) moment_ = n, momentMs_ = recorder_.progress().ms, dirty_ = true;
        } else if (!held_) {
          recorder_.stop(Recorder::End::Pressed);
        }
      } else if (!held_) {
        let_[b] = false;                             // pressed too early: it has to be let go as well
      }
      return;
    }
    recognizer_.edge(input::Button(b), e.down, e.ms);
    input::Gesture g;
    while (recognizer_.poll(g)) gesture(g), setTaps();
  };
  platform::ButtonEdge e;
  while (board_.buttons().poll(e)) take(e);
  while (!injected_.empty() && injected_.front().ms <= now()) {
    e = injected_.front();
    injected_.erase(injected_.begin());
    take(e);
  }
  if (recording_) return;
  recognizer_.tick(now());
  input::Gesture g;
  while (recognizer_.poll(g)) gesture(g), setTaps();
}

void Application::timers() {
  const int64_t t = now();
  const auto due = [&](int64_t& next, int64_t every) {
    if (t < next) return at(next), false;
    next = t + every;
    return at(next), true;
  };
  if (due(nextPower_, kPowerMs)) {
    readPower(false);
    connection_.watch();
  }
  if (noticeUntil_) {
    if (t >= noticeUntil_) clearNotice();
    else at(noticeUntil_);
  }
  if (place_ == Place::Home && position_ < 0) {
    if (const Problem* pending = pendingProblem(); pending && !pending->shown) {
      if (screen_.settled() && !dirty_) (pending == &netProblem_ ? netProblem_ : onlineProblem_).shown = true;
      else at(t + 50);
    }
  }
  if (brokenAt_ && t >= brokenAt_ + kSyncFailureMs) brokenAt_ = 0, raise(onlineProblem_, S::SyncFailed, S::HelpSyncFailed);
  else if (brokenAt_) at(brokenAt_ + kSyncFailureMs);

  if (recording_) {
    const Recorder::Progress p = recorder_.progress();
    if (p.state == Recorder::State::Recording) {
      const int64_t since = t - recordedAt_;
      const bool on = since / 500 % 2 == 0;          // half a second on, half off
      if (on != lit_) board_.light().set(lit_ = on);
      at(recordedAt_ + (since / 500 + 1) * 500);
    } else {
      at(t + 50);
    }
  }
  if (undo_.number) {
    if (!undo_.until && screen_.settled() && !dirty_) undo_.until = t + 2000;   // counted from when it is seen
    if (undo_.deleting) deleteNow(), at(t + 200);
    // A finger that is already down pressed in time: what it wants is known when it lets go, or after 320 ms.
    else if (undo_.until && t >= undo_.until && (recognizer_.down(input::Button::Select) || recognizer_.down(input::Button::Switch))) at(t + 20);
    else if (undo_.until && t >= undo_.until) deleteNow();
    else at(undo_.until ? undo_.until : t + 50);
  }
  if (switchHeld_) {                                 // Connect: hold Switch for about 0.6 s
    if (!raw_[1] || place_ != Place::Connect) switchHeld_ = 0;
    else if (t >= switchHeld_ + 600) switchHeld_ = 0, leaveConnect();
    else at(switchHeld_ + 600);
  }
  wiredTimer();
  if (place_ == Place::Home && !recording_) {        // awake for long, e.g. on a cable: "now" must not stay for hours
    if (t >= agesAt_) agesAt_ = t + kAgesMs, dirty_ = true;
    at(agesAt_);
  }
  if (syncUntil_) {
    if (t >= syncUntil_) syncUntil_ = 0, syncNote_ = 0, dirty_ = true;
    else at(syncUntil_);
  }
  if (const auto c = syncWatch_.update(t)) speaker_.cue(*c);
  if (cardReady_ && !recording_ && !working_ && place_ != Place::Playing && due(nextTidy_, kTidyMs)) {
    work([this] {                                    // freeing space and looking after the card, in small steps
      const uint32_t before = library_->revision();
      const bool more = library_->tidy();
      const bool found = library_->revision() != before;       // a recording that an error had cut off (REQ-REC-10)
      if (more || found) post([this, more, found] { if (more) nextTidy_ = 0; if (found) rowsPage_ = -1, dirty_ = true; });
    });
  }
  if (place_ == Place::NoCard && due(nextCard_, kCardMs)) {
    const services::CardState c = library_->open();
    cardReady_ = c == services::CardState::Ready || c == services::CardState::ReadOnly;
    if (cardReady_) enterHome(), online_.changed();
    const bool foreign = c == services::CardState::Foreign;
    if (foreign != foreign_) foreign_ = foreign, dirty_ = true;
  } else if (cardReady_ && library_->state() == services::CardState::Missing && !recording_) {
    cardTrouble();
  }
  if (place_ == Place::Playing && speaker_.playback() != services::Playback::Playing) {
    const bool failed = speaker_.playback() == services::Playback::Failed;
    place_ = Place::Menu, playing_ = 0, dirty_ = true;
    lastPress_ = t;                                  // listening was use: sleep only after its usual time
    recognizer_.reset();
    if (failed) say(std::string(tr(S::CannotPlay, s_.language)));
  }
  if (place_ == Place::Radio) {
    if (radioWaits_) playRadio();
    if (t - lastPress_ >= 2 * 3600 * 1000) leaveRadio();                         // 2 h without a press
    else at(radioWaits_ ? t + 200 : lastPress_ + 2 * 3600 * 1000);
  }
  // The question about online processing: once per waking, on an idle Home (REQ-PRV-7).
  if (!askedNow_ && place_ == Place::Home && !undo_.number && !recording_ && s_.consent == model::Consent::Unasked) {
    bool key;
    { Lock hold(*lock_); key = keyState_.configured; }
    if (key && t - lastPress_ < 2000) at(lastPress_ + 2000);
    else if (key) askedNow_ = true, ask(Place::Home);
  }
  setTaps();
}

void Application::readPower(bool first) {
  const platform::PowerState p = board_.power().read();
  const int64_t t = now();
  if (const auto c = computer_.update(p.computer, t); c && !first) speaker_.cue(*c);
  if (computer_.pending()) nextPower_ = std::min(nextPower_, t + 100), at(nextPower_);
  const bool charging = battery_.known() && battery_.charging(), computer = battery_.computer();
  const int percent = battery_.known() ? battery_.percent() : -1;
  if (first || t >= nextLevel_ || p.computer != battery_.computer()) {
    battery_.update(p.millivolts, p.computer, t, utc());
    nextLevel_ = t + kLevelMs;
  }
  batteryNow_ = battery_.percent();
  low_ = battery_.low() && !battery_.charging();
  connection_.setLowBattery(low_);
  if (charging != battery_.charging() || computer != battery_.computer() || (percent != battery_.percent() && (s_.ring || place_ == Place::Battery))) dirty_ = true;
  if (place_ == Place::Charge && !battery_.mustRest() && cardReady_) enterHome();
  if (recording_ && !power::safeToRecord(p.millivolts, p.computer)) {            // REQ-REC-11, not on one bad reading
    unsafe_ = unsafe_ ? unsafe_ : t;
    if (t - unsafe_ >= kUnsafeMs) recorder_.stop(Recorder::End::BatteryLow);
  } else {
    unsafe_ = 0;
  }
  if (first) nextLow_ = t + kLowMs;
  if (!first && t >= nextLow_) {
    nextLow_ = t + kLowMs;
    if (battery_.mustRest() && !recording_ && place_ != Place::Playing && place_ != Place::Radio && place_ != Place::Charge)
      place_ = Place::Charge, dirty_ = true;
  }
}

void Application::cardTrouble() {
  board_.log("[Card] lost");
  letPlaceGo();
  library_->close();
  homeVisual_.reset();
  homeVisualInitialized_ = false;
  cardReady_ = false, book_ = {}, undo_ = {}, rowsPage_ = -1, foreign_ = false;
  place_ = Place::NoCard, dirty_ = true;
  nextCard_ = now() + kCardMs;
}

// ---- Results of a recording -------------------------------------------------------

void Application::takeOutcome() {
  if (!recording_) return;
  const auto o = recorder_.takeOutcome();
  if (!o) return;
  if (!held_) recognizer_.absorb(input::Button::Select), recognizer_.absorb(input::Button::Switch);
  recording_ = capturing_ = false, unsafe_ = 0;
  board_.light().set(lit_ = false);
  recognizer_.reset();                               // the stopping press does nothing else (REQ-BTN-5)
  // Record stays selected, so that the next press records again. The new note is first in the list.
  position_ = -1;
  savedNote_ = 0;
  if (o->result == Recorder::Result::Saved) {
    clearNotice();
    savedNote_ = o->note.number;
    if (!library_->demo()) online_.recorded(o->note.number), compact_.want(o->note.number);   // Demo notes stay on the Recorder
  } else {
    const S word = o->result == Recorder::Result::NoAudio ? S::NoAudio : o->result == Recorder::Result::StorageFull ? S::StorageFull : S::RecFailed;
    say(std::string(tr(word, s_.language)));
  }
  board_.log("[Rec] result " + std::to_string(int(o->result)) + " end " + std::to_string(int(o->end)) + " lost " + std::to_string(o->lost));
  place_ = Place::Home, rowsPage_ = -1, dirty_ = true;
  lastPress_ = now();
  if (o->end == Recorder::End::BatteryLow) nextLow_ = now() + 3000;
}

// ---- News from the services ----------------------------------------------------------

void Application::raise(Problem& slot, S word, S help) {
  if (slot.word == word) return;                     // the same trouble is not new again
  slot = {word, help, now(), false};
  dirty_ = true;
}

void Application::applyConnection() {
  const services::ConnectionState n = connection_.state();
  using connect::Trouble;
  if (n.up) netProblem_ = {};
  else if (n.saved && n.lastJoin != net_.lastJoin) {
    switch (n.lastJoin) {
      case Trouble::None: netProblem_ = {}; break;
      case Trouble::Password: raise(netProblem_, S::WifiRefused, S::HelpWifiRefused); break;
      case Trouble::NotFound: raise(netProblem_, S::NoKnownWifi, S::HelpNoKnownWifi); break;
      case Trouble::NoAnswer: raise(netProblem_, S::WifiNoAnswer, S::HelpWifiNoAnswer); break;
      default: raise(netProblem_, S::WifiError, S::HelpWifiError); break;
    }
  }
  if (!n.saved) netProblem_ = {};
  if (n.up != net_.up || n.appLinked != net_.appLinked || n.joining != net_.joining || n.network != net_.network ||
      place_ == Place::Connect || place_ == Place::Sheet) dirty_ = true;
  if (n.up && !net_.up) online_.changed();
  wasUp_ = wasUp_ || n.up;
  net_ = n;
}

void Application::onOnline(const services::OnlineEvent& e) {
  using Kind = services::OnlineEvent::Kind;
  using online::Problem;
  dirty_ = true;
  static const char* const names[] = {"connecting", "transcribing", "transcript", "no speech", "summarizing", "finished", "failed", "key checked"};
  if (e.kind != Kind::Transcribing || e.part <= 1)
    board_.log(std::string("[Online] ") + names[int(e.kind)] + " note " + std::to_string(e.number) + (e.problem == Problem::None ? "" : " problem " + std::to_string(int(e.problem))));
  const bool fresh = e.number && e.number == savedNote_ && place_ == Place::Home && !recording_;
  switch (e.kind) {
    case Kind::Connecting: busyNote_ = e.number, busyWord_ = S::Connecting, onlineBusy_ = true; break;
    case Kind::Transcribing: busyNote_ = e.number, busyWord_ = S::Transcribing, onlineBusy_ = true; onlineProblem_ = {}; break;
    case Kind::Summarizing: busyNote_ = e.number, busyWord_ = S::Summarizing, onlineBusy_ = true; break;
    case Kind::TranscriptReady:
      rowsPage_ = -1, onlineProblem_ = {};
      if (e.number == savedNote_ && !recording_) speaker_.cue(sound::Cue::TextReady);
      if (fresh && s_.home != model::Home::Hero) clearNotice(), openNote(e.number);
      savedNote_ = e.number == savedNote_ ? 0 : savedNote_;
      break;
    case Kind::NoSpeech: rowsPage_ = -1; break;
    case Kind::Finished: busyNote_ = 0, onlineBusy_ = false, rowsPage_ = -1, showTranslation(e.number); break;
    case Kind::KeyChecked: {
      Lock hold(*lock_);
      keyState_.checking = false, keyState_.checked = utc();
      keyState_.status = e.problem == Problem::None ? "working" : e.problem == Problem::KeyRejected ? "invalid"
                         : e.problem == Problem::NoCredit ? "nocredit" : e.problem == Problem::Busy ? "ratelimited" : "unknown";
      break;
    }
    case Kind::Failed:
      switch (e.problem) {
        case Problem::Offline: if (net_.up) raise(onlineProblem_, S::Offline, S::HelpOffline); break;
        case Problem::Busy:
        case Problem::Broken: raise(onlineProblem_, S::ApiBusy, S::HelpApiBusy); break;
        case Problem::KeyRejected: raise(onlineProblem_, S::KeyInvalid, S::HelpKeyInvalid); break;
        case Problem::NoCredit: raise(onlineProblem_, S::NoCredit, S::HelpNoCredit); break;
        case Problem::ModelGone:
        case Problem::Refused: raise(onlineProblem_, S::TranscriptionFailed, S::HelpFailed); break;
        case Problem::Unreadable: raise(onlineProblem_, S::AudioMissing, S::HelpFailed); break;
        case Problem::NotStored: raise(onlineProblem_, S::StorageFull, S::CardFull); break;
        default: break;
      }
      break;
  }
}

void Application::onSync(services::SyncEvent event, uint32_t number) {
  const bool deleted = event == services::SyncEvent::Deleted;
  syncWatch_.activity(event == services::SyncEvent::Delivered || deleted, now());
  if (deleted) {
    rowsPage_ = -1;
    if (book_.note.number == number && place_ != Place::Home && !recording_) letPlaceGo(), toHome(false);
  }
  syncNote_ = event == services::SyncEvent::Started ? number : syncNote_;
  // A transfer that breaks off although nobody here ended it. The app tries again; only a pause of 10 s is worth a word.
  const bool ours = resting_ || clearing_ || recording_ || place_ == Place::Radio || !s_.wifiSync;
  brokenAt_ = event == services::SyncEvent::Stopped && !ours ? now() : 0;
  if (event == services::SyncEvent::Delivered && onlineProblem_.word == S::SyncFailed) onlineProblem_ = {};
  syncUntil_ = now() + 4000;
  dirty_ = true;
}

}  // namespace app
