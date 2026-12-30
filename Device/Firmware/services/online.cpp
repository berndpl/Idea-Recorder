#include "services/online.h"

#include <algorithm>

#include "core/model/insights_json.h"
#include "core/json/view.h"
#include "core/text/text.h"

namespace services {

using model::Note;
using model::TextState;
using online::Need;
using online::Problem;
using platform::Lock;

namespace {
constexpr size_t kBuffer = 16 * 1024;
constexpr int64_t kLookMs = 60'000;               // changed() and the other requests come sooner
constexpr int64_t kLeastMs = 60'000;              // a request gets at least this, or a late one would never succeed
constexpr int kBrokenLimit = 5;                   // each unusable answer costs money
constexpr char kKeyFile[] = "online-key";
constexpr size_t kPreview = 160, kTitle = 80;

void add(std::vector<uint32_t>& list, uint32_t n) {
  std::erase(list, n);
  if (list.size() >= 16) list.erase(list.begin());
  list.push_back(n);
}
}  // namespace

Online::Online(platform::Board& board, Library& library, OnlineHost& host)
    : b_(board), library_(library), host_(host), transport_(board), buffer_(static_cast<uint8_t*>(board.allocate(kBuffer))),
      mutex_(board.tasks().mutex()), signal_(board.tasks().signal()) {
  if (buffer_) client_ = std::make_unique<net::Client>(transport_, buffer_, kBuffer, [this] { return stopNow(); });
}

void Online::start() {
  b_.tasks().start("online", platform::Priority::Low, kStack, [this] {
    for (;;) if (const int64_t wait = step(); wait > 0) signal_->wait(wait);
  });
}

void Online::wake() { { Lock l(*mutex_); wake_ = true; } signal_->set(); }
void Online::recorded(uint32_t n) { { Lock l(*mutex_); add(fresh_, n); } signal_->set(); }
void Online::transcribe(uint32_t n) { { Lock l(*mutex_); add(manual_, n); } signal_->set(); }
void Online::checkKey() { { Lock l(*mutex_); check_ = true; } signal_->set(); }
void Online::keySaved() { { Lock l(*mutex_); keySaved_ = true; } signal_->set(); }
void Online::changed() { signal_->set(); }
void Online::forget(uint32_t n) {
  {
    Lock l(*mutex_);
    std::erase(manual_, n), std::erase(fresh_, n), add(forget_, n);
    if (number_ == n) abort_ = true;
  }
  signal_->set();
}

int64_t Online::utc() {
  int64_t s = 0;
  // Before the clock is set, time since start serves: such delays are simply over once the clock is right.
  return b_.clock().utc(s) ? s : b_.clock().ms() / 1000;
}

bool Online::stopNow() { return !checking_ && (abort_ || host_.consent() != model::Consent::Yes || !host_.allowed()); }

bool Online::enough(const Job& job) {
  if (b_.clock().ms() >= deadline_) return true;
  Lock l(*mutex_);
  return !job.urgent && (!fresh_.empty() || !manual_.empty());  // the finished parts are kept
}

void Online::reject(bool rejected) {
  if (rejected_ == rejected) return;
  rejected_ = rejected;
  library_.saveBlob(kKeyFile, rejected ? "rejected" : "");
}

void Online::takeRequests() {
  std::vector<uint32_t> gone;
  bool woken = false, saved = false;
  {
    Lock l(*mutex_);
    gone.swap(forget_), std::swap(woken, wake_), std::swap(saved, keySaved_);
  }
  if (woken) pacer_.wake(b_.clock().ms()), nothing_ = false, tidy_ = delayed_ = true;
  if (library_.state() != CardState::Ready) {
    // Nothing of this can be done without the card, and none of it may be lost.
    Lock l(*mutex_);
    for (const uint32_t n : gone) add(forget_, n);
    keySaved_ |= saved;
    return;
  }
  if (!rejected_) {
    std::string s;
    rejected_ = library_.loadBlob(kKeyFile, s, 16) && s == "rejected";
  }
  if (saved) reject(false), pacer_.clearPause(), delayed_ = true, releaseOthers();
  if (!gone.empty()) clearSlots([&](const Parts& p) { return std::find(gone.begin(), gone.end(), p.number) != gone.end(); });
  if (tidy_) {
    tidy_ = false;
    clearSlots([&](const Parts& p) {
      Note n;
      return !library_.find(p.number, n) || n.created != p.created || n.text == TextState::Done;
    });
  }
}

int64_t Online::step() {
  // Told at the end only: whoever asks during a search still hears the last answer, not a "nothing to do" in between.
  bool more = false;
  const int64_t wait = round(more);
  awake_ = more;
  return wait;
}

int64_t Online::round(bool& more) {
  if (!client_) return kLookMs;                   // no memory was left at start; the device works without
  takeRequests();
  bool check = false;
  { Lock l(*mutex_); std::swap(check, check_); }
  if (check) runKeyCheck();

  // The gate: without all of this, not even a connection is opened (REQ-PRV-1, SC-7).
  if (library_.state() != CardState::Ready || host_.consent() != model::Consent::Yes || !host_.allowed() || host_.apiKey().empty()) return kLookMs;
  if (!rejected_) return kLookMs;                 // the card came back after the requests were taken
  if (*rejected_) {
    bool asked = false;
    { Lock l(*mutex_); asked = !manual_.empty(), manual_.clear(); }
    if (asked) send({OnlineEvent::Failed, 0, 0, 0, Problem::KeyRejected, {}});
    return kLookMs;
  }

  Job job;
  int64_t wait = kLookMs;
  if (!pick(job, wait, more)) return wait;
  if (!reach(job.note.number)) return kLookMs;

  const int64_t now = b_.clock().ms();
  {
    Lock l(*mutex_);                              // forget() may have come since the search
    number_ = job.note.number;
    abort_ = std::find(forget_.begin(), forget_.end(), job.note.number) != forget_.end();
  }
  deadline_ = now + pacer_.allowance(now, online::partsOf(job.note.samples), job.urgent);
  pacer_.started(now);
  const End end = work(job);
  pacer_.ended(b_.clock().ms());
  more = awake_ = true;                           // until the next look, which follows at once
  number_ = 0, nothing_ = false;
  if (end != End::Later || !exists(job.note)) {
    Lock l(*mutex_);
    std::erase(manual_, job.note.number), std::erase(fresh_, job.note.number);
  }
  if (end == End::Done) releaseOthers();
  send({OnlineEvent::Finished, job.note.number, 0, 0, Problem::None, {}});
  return 1;                                       // look for more at once; the pacer decides
}

bool Online::pick(Job& job, int64_t& wait, bool& more) {
  const int64_t now = b_.clock().ms(), idle = host_.idleMs();
  const bool joined = host_.joined();
  std::vector<uint32_t> manual, fresh;
  { Lock l(*mutex_); manual = manual_, fresh = fresh_; }
  for (const uint32_t n : manual) {
    if (library_.find(n, job.note) && job.note.text != TextState::Done) return job.manual = job.urgent = true;
    Lock l(*mutex_);
    std::erase(manual_, n);
  }
  std::sort(fresh.rbegin(), fresh.rend());
  for (const uint32_t n : fresh) {
    if (library_.find(n, job.note) && online::needOf(job.note) == Need::Transcript) {
      if (pacer_.may(now, idle, true, joined)) return job.urgent = true;
      wait = kLookMs;
      return false;                               // no network, or asleep: older notes would do no better
    }
    Lock l(*mutex_);
    std::erase(fresh_, n);
  }
  if (nothing_ && seen_ == library_.revision()) return false;
  seen_ = library_.revision();
  online::Choice choice(utc());
  std::vector<Note> rows;
  for (uint32_t from = 0;; from += uint32_t(rows.size())) {
    rows.clear();
    if (!library_.list(from, 32, rows) || rows.empty()) break;
    if (std::any_of(rows.begin(), rows.end(), [&](const Note& n) { return choice.offer(n); })) break;
  }
  if (!choice.found()) {
    nothing_ = !choice.next();
    if (choice.next()) wait = std::clamp<int64_t>((choice.next() - utc()) * 1000, 1000, kLookMs);
    return false;
  }
  if (!pacer_.may(now, idle, false, joined)) {
    const int64_t w = pacer_.waitMs(now, idle, joined);
    more = w >= 0 && w <= kLookMs;
    wait = w < 0 ? kLookMs : std::clamp<int64_t>(w, 100, kLookMs);
    return false;
  }
  job.note = choice.note();
  return true;
}

bool Online::reach(uint32_t number) {
  if (host_.joined()) return true;
  send({OnlineEvent::Connecting, number, 0, 0, Problem::None, {}});
  if (host_.connect()) return true;
  pacer_.noNetwork(b_.clock().ms());
  { Lock l(*mutex_); std::erase(manual_, number); }  // never repeated by itself (REQ-ONL-5)
  send({OnlineEvent::Failed, number, 0, 0, Problem::Offline, {}});
  send({OnlineEvent::Finished, number, 0, 0, Problem::None, {}});
  return false;
}

void Online::runKeyCheck() {
  Problem p = Problem::Offline;
  checking_ = true;
  if (host_.joined() || host_.connect()) {
    std::string reply;
    deadline_ = INT64_MAX;
    p = exchange(online::keyCheckRequest(host_.apiKey()), reply);
  }
  checking_ = false;
  if (library_.state() == CardState::Ready) {
    if (p == Problem::None && rejected_ == true) reject(false), releaseOthers();
    if (p == Problem::KeyRejected) reject(true);
  }
  send({OnlineEvent::KeyChecked, 0, 0, 0, p, {}});
}

Problem Online::exchange(net::Request r, std::string& reply) {
  if (stopNow()) return Problem::Cancelled;       // the one place where anything leaves the device
  const int64_t left = deadline_ == INT64_MAX ? INT64_MAX : std::max(deadline_ - b_.clock().ms(), kLeastMs);
  r.sendMs = std::min(r.sendMs, left), r.replyMs = std::min(r.replyMs, left);
  net::Reply head;
  const net::Fault f = client_->fetch(r, head, reply);
  return online::problemOf(f, head.status, reply);
}

bool Online::exists(const Note& note) {
  Note now;
  return library_.find(note.number, now) && now.created == note.created;
}

bool Online::change(Note& note, const std::function<void(Note&)>& edit) {
  Note now;
  // A note in its Undo time cannot be found, but must be in order if it comes back.
  if (library_.find(note.number, now) && now.created == note.created) note = now;
  edit(note);
  return library_.update(note);
}

void Online::releaseOthers() {
  if (!delayed_) return;
  delayed_ = false, nothing_ = false;
  std::vector<Note> rows;
  for (uint32_t from = 0;; from += uint32_t(rows.size())) {
    rows.clear();
    if (!library_.list(from, 32, rows) || rows.empty()) return;
    for (Note& n : rows) if (online::release(n)) library_.update(n);
  }
}

Online::End Online::work(Job& job) {
  std::string text;
  if (online::needOf(job.note) == Need::Extras && !job.manual) {
    if (!library_.readText(job.note.number, Part::Text, text) || text.empty()) return fail(job, Problem::Unreadable, true);
  } else {
    const End e = transcript(job, text);
    if (e != End::Done || text.empty()) return e;
    // Its row is final now. What follows belongs to an ordinary note with a transcript.
    job.manual = false;
    releaseOthers();
    if (enough(job)) return End::Later;
  }
  return extras(job, text);
}

Online::End Online::transcript(Job& job, std::string& text) {
  Note& note = job.note;
  const Note before = note;
  const auto finish = [&] {
    if (!change(note, [&](Note& n) {
          n.text = TextState::Done, n.attempts = 0, n.retryAt = 0;
          n.preview = std::string(text::clip(text, kPreview));
        })) return false;
    clearSlots([&](const Parts& p) { return p.number == note.number; });
    return true;
  };
  // Power was lost between storing the text and its row: nothing has to be sent again.
  if (!job.manual && library_.readText(note.number, Part::Text, text) && !text.empty()) return finish() ? End::Done : fail(job, Problem::NotStored, false);
  text.clear();

  online::Transcription heard;
  Problem p = Problem::Unreadable;
  {
    const std::unique_ptr<Reader> reader = library_.read(note.number, Part::Audio);
    if (!reader) return library_.state() == CardState::Ready ? fail(job, p, false) : End::Later;
    change(note, [](Note& n) { n.text = TextState::Running; });
    p = listen(job, *reader, heard);
  }
  if (p == Problem::None && stopNow()) p = Problem::Cancelled;
  if (p == Problem::Cancelled || (p == Problem::Unreadable && library_.state() != CardState::Ready)) {
    change(note, [&](Note& n) { n.text = job.manual ? before.text : TextState::Waiting; });
    return End::Later;
  }
  if (p != Problem::None) return fail(job, p, false);
  if (online::wordless(heard.text)) {
    change(note, [](Note& n) { n.text = TextState::NoSpeech, n.attempts = 0, n.retryAt = 0; });
    clearSlots([&](const Parts& s) { return s.number == note.number; });
    send({OnlineEvent::NoSpeech, note.number, 0, 0, Problem::None, {}});
    return End::Done;
  }
  text = std::move(heard.text);
  if (!library_.writeText(note.number, Part::Text, text) || !finish()) return text.clear(), fail(job, Problem::NotStored, false);
  send({OnlineEvent::TranscriptReady, note.number, 0, 0, Problem::None, std::move(heard.languages)});
  return End::Done;
}

Problem Online::listen(Job& job, Reader& reader, online::Transcription& out) {
  const Note& note = job.note;
  const auto ask = [&](online::AudioUpload& up, online::Transcription& t) {
    std::string reply;
    net::Request r = online::transcriptionRequest(host_.apiKey(), up);
    const Problem p = exchange(std::move(r), reply);
    return p != Problem::None ? p : online::readTranscription(reply, t);
  };
  const auto show = [&](int part, int parts) { send({OnlineEvent::Transcribing, note.number, part, parts, Problem::None, {}}); };

  if (note.compact) {
    const std::unique_ptr<Reader> mp3 = library_.read(note.number, Part::Compact);
    if (mp3 && mp3->size() <= online::kWhole * 2) {
      ReaderSource source(*mp3);
      online::AudioUpload up(source, host_.language());
      show(1, 1);
      return ask(up, out);
    }
  }
  ReaderSource source(reader);
  online::Wave wave;
  if (!online::readWave(source, wave)) return Problem::Unreadable;
  Parts done = loadParts(note, wave.samples);
  const bool several = wave.samples > online::kWhole;
  while (done.next < wave.samples) {
    if (!done.texts.empty() && (enough(job) || !exists(note))) return Problem::Cancelled;
    online::Span span;
    if (!online::nextPart(source, wave, done.next, buffer_, kBuffer, [this] { return stopNow(); }, span)) {
      return stopNow() ? Problem::Cancelled : Problem::Unreadable;
    }
    const int part = int(done.texts.size()) + 1;
    show(part, part - 1 + online::partsOf(wave.samples - done.next));
    online::AudioUpload up(source, wave, span, host_.language());
    online::Transcription t;
    if (const Problem p = ask(up, t); p != Problem::None) return p;
    done.next += span.count;
    done.texts.push_back(std::move(t.text));
    for (auto& l : t.languages) if (done.languages.size() < 4 && std::find(done.languages.begin(), done.languages.end(), l) == done.languages.end()) done.languages.push_back(l);
    if (several) saveParts(done);                 // if this fails, only a retry gets dearer
  }
  out.text = online::joinTexts(done.texts), out.languages = std::move(done.languages);
  return Problem::None;
}

Online::End Online::extras(Job& job, const std::string& text) {
  Note& note = job.note;
  send({OnlineEvent::Summarizing, note.number, 0, 0, Problem::None, {}});
  std::string reply;
  const auto ask = [&](std::string body) {
    net::TextSource source(std::move(body));
    return exchange(online::textRequest(host_.apiKey(), source), reply);
  };
  // Title, category and insights, made from the transcript or from its translation.
  const auto summarize = [&](const std::string& from, bool translation) {
    const std::string perspective = host_.perspective();
    model::Insights in;
    Problem p = ask(online::insightsBody(from, perspective, host_.language()));
    if (p == Problem::None) p = online::readInsightsReply(reply, perspective, in);
    if (p == Problem::Cancelled || !exists(note)) return End::Later;
    if (p != Problem::None) return fail(job, p, true);
    if (!library_.writeText(note.number, Part::Insights, model::toJson(in)) || !change(note, [&](Note& n) {
          n.insights = true, n.attempts = 0, n.retryAt = 0;
          n.title = std::string(text::clip(in.title, kTitle));
          n.category = in.actions ? in.actions->category : "";
          if (translation) n.translation = model::Translation::Done;
          else n.language = in.language;
        })) return fail(job, Problem::NotStored, true);
    return End::Done;
  };
  // A note from before there were translations is asked for its language, too.
  if (!note.insights || (note.language.empty() && online::wantsTranslation(note))) {
    if (const End e = summarize(text, false); e != End::Done) return e;
    if (enough(job)) return End::Later;
  }
  std::string translated;
  if (!note.formatted || (note.translation == model::Translation::None && online::wantsTranslation(note))) {
    const bool foreign = online::foreign(note.language);
    double cost = 0;
    std::string markdown;                         // stays empty as the mark for "skipped: too long"
    if (text.size() <= online::kFormatBytes) {
      Problem p = ask(foreign ? online::translationBody(text, host_.language()) : online::formatBody(text));
      if (p == Problem::None) p = online::readFormatReply(reply, markdown, cost);
      if (p == Problem::Cancelled || !exists(note)) return End::Later;
      if (p != Problem::None) return fail(job, p, true);
    }
    if (!library_.writeText(note.number, Part::Formatted, markdown) ||
        !change(note, [&](Note& n) {
          n.formatted = true, n.attempts = 0, n.retryAt = 0;
          n.formattedCost = uint32_t(std::min(cost * 1e9 + 0.5, 4e9));
          if (!foreign) return;
          n.translation = markdown.empty() ? model::Translation::TooLong : model::Translation::Text;
          if (!markdown.empty()) n.preview = std::string(text::clip(markdown, kPreview));
        })) return fail(job, Problem::NotStored, true);
    if (note.translation == model::Translation::Text) translated = std::move(markdown);
  }
  // The model keeps to the language of what it reads, whatever it is told. So a foreign note is summarized once more, from its
  // translation: 0.0004 US dollars and a few seconds, only for such notes.
  if (note.translation == model::Translation::Text) {
    if (!translated.empty() && enough(job)) return End::Later;
    if (translated.empty() && (!library_.readText(note.number, Part::Formatted, translated) || translated.empty())) return fail(job, Problem::Unreadable, true);
    return summarize(translated, true);
  }
  return End::Done;
}

Online::End Online::fail(Job& job, Problem p, bool hasText) {
  if (p == Problem::KeyRejected) reject(true);
  change(job.note, [&](Note& n) {
    if (hasText) {
      const bool useless = online::permanent(p) || (p == Problem::Broken && n.attempts + 1 >= kBrokenLimit);
      if (useless) n.attempts = online::kGivenUp, n.retryAt = 0;
      else if (p != Problem::KeyRejected) online::failed(n, utc());
    } else if (job.manual || online::permanent(p)) {
      n.text = TextState::Failed, n.retryAt = 0;  // offered as Transcribe again, never repeated by itself
    } else {
      n.text = TextState::Waiting;
      if (p != Problem::KeyRejected) online::failed(n, utc());
    }
  });
  delayed_ = true;
  send({OnlineEvent::Failed, job.note.number, 0, 0, p, {}});
  return End::Failed;
}

// ---- Finished parts ---------------------------------------------------------

static std::string slotName(int i) { return "online-" + std::to_string(i); }

Online::Parts Online::loadSlot(int i) {
  using json::View;
  Parts p;
  std::string s;
  if (!library_.loadBlob(slotName(i).c_str(), s, 512 * 1024) || s.empty()) return p;
  const View v = View::parse(s);
  double number = 0, samples = 0, next = 0, created = 0;
  const auto strings = [](View list, std::vector<std::string>& out) {
    return list.each([&](View t) { std::string x; return t.text(x) && (out.push_back(std::move(x)), true); });
  };
  if (!v["number"].number(number) || !v["samples"].number(samples) || !v["next"].number(next) || !v["created"].number(created) ||
      !strings(v["texts"], p.texts) || !strings(v["languages"], p.languages) || number < 1 || next < 0 || next > samples || samples > 4e9) return {};
  p.number = uint32_t(number), p.samples = uint32_t(samples), p.next = uint32_t(next), p.created = int64_t(created);
  return p;
}

Online::Parts Online::loadParts(const Note& note, uint32_t samples) {
  if (samples > online::kWhole) {
    for (int i = 0; i < kSlots; i++) {
      Parts p = loadSlot(i);
      if (p.number == note.number && p.created == note.created && p.samples == samples) return p;
    }
  }
  Parts p;
  p.number = note.number, p.samples = samples, p.created = note.created;
  return p;
}

bool Online::saveParts(const Parts& p) {
  // The same slot again, else an empty one, else that of the oldest note, which is last in the queue.
  int slot = 0;
  uint32_t oldest = UINT32_MAX;
  for (int i = 0; i < kSlots; i++) {
    const uint32_t n = loadSlot(i).number;
    if (n == p.number) { slot = i; break; }
    if (n < oldest) oldest = n, slot = i;
  }
  const auto strings = [](const std::vector<std::string>& list) {
    std::string s = "[";
    for (const auto& t : list) s += (s.size() > 1 ? "," : "") + json::quote(t);
    return s + "]";
  };
  return library_.saveBlob(slotName(slot).c_str(), "{\"number\":" + std::to_string(p.number) + ",\"created\":" + std::to_string(p.created) +
      ",\"samples\":" + std::to_string(p.samples) + ",\"next\":" + std::to_string(p.next) + ",\"languages\":" + strings(p.languages) +
      ",\"texts\":" + strings(p.texts) + "}");
}

void Online::clearSlots(const std::function<bool(const Parts&)>& unwanted) {
  for (int i = 0; i < kSlots; i++) if (const Parts p = loadSlot(i); p.number && unwanted(p)) library_.saveBlob(slotName(i).c_str(), "");
}

}  // namespace services
