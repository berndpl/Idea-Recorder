// What a press does in each state (spec 3.3).
#include <algorithm>

#include "app/application.h"
#include "core/image/png.h"
#include "core/model/screenshot_name.h"
#include "core/radio/stations.h"
#include "core/ui/format.h"
#include "platform/build.h"

namespace app {

using platform::Lock;
using services::Recorder;
using sound::Cue;
using sound::Step;
using ui::S;
using ui::tr;

// How presses are told from double-taps. A list acts at once and corrects itself on a double-tap, so that moving
// feels immediate; opening a note from Home waits, so that it does not flash up (spec 2.3).
void Application::setTaps() {
  using input::Button;
  using input::Taps;
  Taps select = Taps::Immediate, other = Taps::Immediate;
  if (place_ == Place::Home) select = position_ >= 0 && !onSettings() ? Taps::Wait : Taps::Immediate;
  switch (place_) {
    case Place::Note:
    case Place::Part: other = Taps::Single; break;             // each press stands alone: menu, then the next row
    case Place::Playing:
    case Place::Connect: select = Taps::Single; break;
    case Place::Radio: select = Taps::Single, other = Taps::Wait; break;   // changing the station must not step the volume
    default: break;
  }
  if (place_ == Place::Connect) other = Taps::Single;
  if ((undo_.number && !undo_.deleting) || recording_) select = other = Taps::Single;
  recognizer_.setTaps(Button::Select, select);
  recognizer_.setTaps(Button::Switch, other);
}

void Application::gesture(const input::Gesture& g) {
  using input::Button;
  using input::Kind;
  if (platform::developmentBuild()) {
    perfEdge_ = g.edge;
    static const char* const names[] = {"classified ", "classified double ", "classified long ", "released ", "classified both ", "classified both long "};
    trace(g.edge, std::string(names[int(g.kind)]) + (g.button == Button::Select ? "Select" : "Switch"), 0);
  }
  const bool isSelect = g.button == Button::Select;
  const Place where = place_;
  if (where == Place::NoCard || where == Place::Charge || where == Place::Unsupported || recording_) return;
  savedNote_ = 0;                                    // the user went on: a transcript no longer opens by itself
  if (g.kind == Kind::HoldEnd) {
    if (where == Place::Radio && isSelect) leaveRadio();
    return;
  }
  // "Action, then hands-free" (spec 3.3), also where the action has just opened a state with its own Select. Not for
  // Delete: there the second press is Undo, so that a double-tap by mistake cannot make a deletion final.
  if (isSelect && g.kind == Kind::Press && g.edge <= chainUntil_ && (where == Place::Playing || where == Place::Connect || where == Place::Radio)) {
    chainUntil_ = 0;
    letPlaceGo();
    return record(false);
  }
  if (where == Place::Playing) {                     // any press of Select stops; nothing else is available (spec 2.4)
    if (isSelect && (g.kind == Kind::Press || g.kind == Kind::Hold || g.kind == Kind::Double)) speaker_.stop(), recognizer_.absorb(g.button);
    return;
  }
  if (g.kind == Kind::BothShort) return screenshot();
  if (g.kind == Kind::BothLong) {
    if (where == Place::Connect) leaveConnect();
    else if (where != Place::Radio) openConnect();
    return;
  }
  if (where == Place::Connect) connection_.touched();
  if (!notice_.empty()) clearNotice();               // notices stay until the next press (REQ-UI-2)

  if (undo_.number && !undo_.deleting) {
    if (isSelect) undo();
    else if (g.kind != Kind::Hold) cue(Step::Next), deleteNow();
    recognizer_.absorb(g.button);
    return;
  }
  if (where == Place::Connect) {
    if (isSelect) leaveConnect(), recognizer_.absorb(g.button);
    else if (g.kind == Kind::Hold) switchHeld_ = g.edge;
    else if (g.kind == Kind::Press && board_.supportsDiskMode() && board_.power().read().computer) {
      if (working_ || !library_->closeForDiskMode()) say(std::string(tr(S::Busy, s_.language)));
      else board_.restartInDiskMode(s_.language == model::Language::German, uint8_t(s_.orientation));
    }
    return;
  }
  if (where == Place::Radio) {
    if (isSelect) { if (g.kind != Kind::Hold) leaveRadio(), recognizer_.absorb(g.button); }  // a hold leaves on release
    else if (g.kind == Kind::Double) setStation((station() + 1) % radio::kStations);
    else {
      const int v = s_.volume >= 100 ? 20 : s_.volume + 20;
      change([&](model::Settings& s) { s.volume = uint8_t(v); });
      s_.volume = uint8_t(v), dirty_ = true;
      speaker_.choose(sound::Choices::from(s_));
      radio_.setLoudness(sound::gain(v)), speaker_.cue(sound::volumeNote(v));
    }
    return;
  }

  if (isSelect) {
    switch (g.kind) {
      case Kind::Press:
        select();
        chainUntil_ = g.at + input::kDoubleSelectMs;
        break;
      case Kind::Double: record(false); break;
      case Kind::Hold: record(true); break;
      default: break;
    }
    return;
  }
  switch (g.kind) {
    case Kind::Press: next(); break;
    case Kind::Double: previous(); break;
    case Kind::Hold: holdSwitch(); break;
    default: break;
  }
}

// ---- Select -----------------------------------------------------------------------

void Application::select() {
  switch (place_) {
    case Place::Home:
      if (position_ < 0) {
        if (const Problem* pending = pendingProblem(); pending && pending->shown) {
          cue(Step::Forward);
          Problem& problem = pending == &netProblem_ ? netProblem_ : onlineProblem_;
          problem.seen = true, explained_ = problem, back_ = Place::Home, place_ = Place::Explain, dirty_ = true;
          return;
        }
        return record(false);
      }
      if (onSettings()) return cue(Step::Forward), openSheet(Sheet::Main);
      if (position_ >= 0) {
        if (!loadHome(ui::homePage(ui::homePlan(s_), position_))) return;
        const size_t row = size_t(position_ - ui::homeStart(ui::homePlan(s_), rowsPage_));
        if (row >= rows_.size()) return;
        cue(Step::Forward);
        openNote(rows_[row].number);
      }
      return;
    case Place::Explain:
      cue(Step::Back);
      place_ = back_, dirty_ = true;
      return;
    case Place::Note: {
      const int pages = (book_.picture() ? 1 : 0) + book_.scroll.pages();
      const int text = page_ + 1 - (book_.picture() ? 1 : 0);
      std::vector<std::string> lines;
      if (page_ + 1 >= pages || !book_.scroll.page(text, lines)) return cue(Step::Back), toHome(false);
      cue(Step::Forward);
      page_++, lines_ = std::move(lines), dirty_ = true;
      return;
    }
    case Place::Menu: return menuAction();
    case Place::Part: {
      std::vector<std::string> lines;
      if (part_ == Part::Topic || !book_.scroll.page(page_ + 1, lines)) {
        cue(Step::Back);
        place_ = Place::Menu, dirty_ = true;
        return;
      }
      cue(Step::Forward);
      page_++, lines_ = std::move(lines), dirty_ = true;
      return;
    }
    case Place::Sheet: {
      if (focus_ < 0) {
        cue(Step::Back);
        if (sheet_ == Sheet::Main) return toHome(true);
        const Sheet from = sheet_;
        static const Item rows[] = {Item::Text, Item::Text, Item::Layout, Item::Sound, Item::Sleep, Item::Privacy};
        return openSheet(Sheet::Main, rows[int(from)]);
      }
      return settingsAction(sheetItems()[size_t(focus_)]);
    }
    case Place::Battery:
    case Place::Storage:
      cue(Step::Back);
      openSheet(Sheet::Main, back_ == Place::Battery ? Item::Battery : Item::Storage);
      return;
    case Place::DeleteAll:
      if (focus_ < 0) { cue(Step::Back); openSheet(Sheet::Main, Item::DeleteAll); return; }
      return deleteAll();
    case Place::Ask: return answer(focus_ == 1);
    case Place::Reset:
      if (focus_ < 0) { cue(Step::Back); openSheet(Sheet::Privacy, Item::Reset); return; }
      cue(Step::Forward);
      if (!cardReady_ || library_->state() != services::CardState::Ready) return reset(false);
      place_ = Place::ResetCard, focus_ = 0, dirty_ = true;
      return;
    case Place::ResetCard:
      if (focus_ < 0) { cue(Step::Back); openSheet(Sheet::Privacy, Item::Reset); return; }
      cue(Step::Forward);
      return reset(focus_ == 1);
    case Place::ResetEnd:
      cue(Step::Back);
      return cardReady_ ? enterHome() : cardTrouble();
    default: return;
  }
}

// ---- Switch -----------------------------------------------------------------------

void Application::step(int by) {
  const auto wrap = [&](int value, int from, int count) { return count <= 0 ? from : from + ((value - from + by) % count + count) % count; };
  switch (place_) {
    case Place::Home: position_ = wrap(position_, -1, int(total_) + 2); break;
    case Place::Menu: {
      const auto rows = menu();
      menuRow_ = rows[size_t(focus_ = wrap(focus_, 0, int(rows.size())))];
      break;
    }
    case Place::Sheet: focus_ = wrap(focus_, -1, int(sheetItems().size()) + 1); break;
    case Place::DeleteAll:
    case Place::Reset: focus_ = wrap(focus_, -1, 2); break;
    case Place::ResetCard: focus_ = wrap(focus_, -1, 3); break;
    case Place::Ask: focus_ = wrap(focus_, 0, 2); break;
    case Place::Battery: range_ = power::Range(wrap(int(range_), 0, 3)); break;
    case Place::Storage: page_ = wrap(page_, 0, 2); break;
    default: return;
  }
  dirty_ = true;
}

void Application::next() {
  switch (place_) {
    case Place::Home:
      cue(Step::Next);
      return step(1);
    case Place::Explain:
      recognizer_.absorb(input::Button::Switch);     // a double-tap only closes it (spec 3.3)
      cue(Step::Back);
      place_ = back_, dirty_ = true;
      return;
    case Place::Note:
      cue(Step::Next);
      return openMenu();
    case Place::Part:
      cue(Step::Back);
      place_ = Place::Menu, dirty_ = true;
      return;
    default:
      cue(Step::Next);
      return step(1);
  }
}

// The first tap has already moved one down; a double-tap means one up.
void Application::previous() {
  if (place_ == Place::Explain) return;
  cue(Step::Next);
  step(-2);
}

void Application::holdSwitch() {
  bool settingsVisible = false;
  if (place_ == Place::Home) {
    const auto plan = ui::homePlan(s_);
    settingsVisible = position_ < 0 || homePageIndex(plan) == ui::homePages(plan, total_) - 1;
  }
  if (settingsVisible || place_ == Place::Explain) {
    cue(Step::SettingsHeld);
    large_ = true;
    return openSheet(Sheet::Main);
  }
  cue(Step::HomeHeld);
  large_ = true;
  const bool inNote = place_ == Place::Note || place_ == Place::Menu || place_ == Place::Part;
  toHome(!inNote);                                   // from a note: still selected; from Home and Settings: Record
}

void Application::toHome(bool focusRecord) {
  if (focusRecord) position_ = -1;
  place_ = Place::Home, book_ = {}, lines_.clear(), rowsPage_ = -1, dirty_ = true;
}

// ---- Notes -----------------------------------------------------------------------

void Application::openNote(uint32_t number) {
  dirty_ = true;
  if (!openBook(*library_, number, book_)) return toHome(false);
  page_ = 0, lines_.clear(), fromHome_ = book_.note.text != model::TextState::Done;
  if (fromHome_) return openMenu();
  place_ = Place::Note;
  book_.scroll.open(library_->read(number, app::readingPart(book_.note)));
  book_.scroll.layout(ui::textPlan(s_, false));
  if (!book_.picture() && !book_.scroll.page(0, lines_)) fromHome_ = true, openMenu();
}

// A new note opens by itself as soon as it has a transcript. If its translation follows while that page is still open, it takes
// the place of the original, on the first page only: whoever has turned pages is reading.
void Application::showTranslation(uint32_t number) {
  model::Note now;
  if (place_ != Place::Note || book_.note.number != number || book_.note.translated()) return;
  if (page_ != (book_.picture() ? 1 : 0) || !library_->find(number, now) || !now.translated()) return;
  if (!openBook(*library_, number, book_)) return;
  book_.scroll.open(library_->read(number, app::readingPart(book_.note)));
  book_.scroll.layout(ui::textPlan(s_, false));
  lines_.clear(), book_.scroll.page(0, lines_);
  page_ = book_.picture() ? 1 : 0, dirty_ = true;
}

void Application::openMenu() {
  notePage_ = page_;
  place_ = Place::Menu, menuRow_ = S::Back, focus_ = 0, first_ = 0, dirty_ = true;
}

// Rows come and go while the menu is open (consent, a running transcription). The focus stays on its words.
std::vector<S> Application::menu() {
  const auto rows = menuRows();
  if (menuRow_ == S::Play || menuRow_ == S::Stop) menuRow_ = rows[1];
  const auto at = std::find(rows.begin(), rows.end(), menuRow_);
  focus_ = at == rows.end() ? 0 : int(at - rows.begin());
  menuRow_ = rows[size_t(focus_)];
  return rows;
}
std::vector<S> Application::menuRows() const {
  std::vector<S> rows{S::Back, place_ == Place::Playing ? S::Stop : S::Play};
  for (const auto part : book_.parts()) rows.push_back(app::name(part, book_.note));
  rows.push_back(S::Delete);
  return rows;
}

void Application::menuAction() {
  menu();
  const S row = menuRow_;
  switch (row) {
    case S::Back:
      cue(Step::Back);
      if (fromHome_) return toHome(false);
      place_ = Place::Note, page_ = notePage_, dirty_ = true;
      lines_.clear();
      book_.scroll.open(library_->read(book_.note.number, app::readingPart(book_.note)));
      book_.scroll.layout(ui::textPlan(s_, false));
      if (const int text = page_ - (book_.picture() ? 1 : 0); text >= 0) book_.scroll.page(text, lines_);
      return;
    case S::Play:
      cue(Step::Forward);
      speaker_.play(book_.note.number);
      playing_ = book_.note.number;
      place_ = Place::Playing, dirty_ = true;
      return;
    case S::Delete: return remove();
    default:
      for (const auto part : book_.parts()) {
        if (app::name(part, book_.note) != row) continue;
        cue(Step::Forward);
        return openPart(part);
      }
      return;
  }
}

void Application::openPart(app::Part p) {
  part_ = p, page_ = 0, lines_.clear();
  place_ = Place::Part, dirty_ = true;
  const uint32_t n = book_.note.number;
  if (p == Part::Topic) return;
  if (p == Part::Transcript || p == Part::Formatted)
    book_.scroll.open(library_->read(n, p == Part::Transcript ? services::Part::Text : services::Part::Formatted));
  else
    book_.scroll.open(partText(p, *book_.insights, s_.language));
  book_.scroll.layout(ui::textPlan(s_, true));
  book_.scroll.page(0, lines_);
}

// ---- Deleting ----------------------------------------------------------------------

void Application::remove() {
  if (undo_.number) return say(std::string(tr(S::Deleting, s_.language)));  // REQ-DEL-3
  if (library_->state() == services::CardState::ReadOnly) return say(std::string(tr(S::NotWritable, s_.language)));
  cue(Step::Delete);
  uint32_t position = 0;
  model::Note n;
  const uint32_t number = book_.note.number;
  if (!library_->find(number, n, &position)) return toHome(false);
  library_->hide(number, true);
  undo_ = {number, n.created, 0, int(position), false};
  position_ = int(position);
  toHome(false);
}
void Application::undo() {
  cue(Step::Undo);
  library_->hide(undo_.number, false);
  position_ = undo_.position;
  undo_ = {}, rowsPage_ = -1, dirty_ = true;
}
void Application::deleteNow() {
  const uint32_t number = undo_.number;
  if (!undo_.deleting) {
    undo_.deleting = true, undo_.until = now(), dirty_ = true, rowsPage_ = -1;
    if (!library_->demo()) {
      compact_.forget(number);
      online_.forget(number);                        // stops its transcription, which holds the audio (REQ-DEL-2)
    }
    position_ = std::min(undo_.position, int(library_->count()) - 1);
    if (busyNote_ == number) busyNote_ = 0;
  }
  const services::Removal r = library_->remove(number, &undo_.created);
  if (r == services::Removal::Busy) {                // the timer asks again; a wait that can be felt gets its word (spec 3.4)
    if (s_.navigation == model::Navigation::Top && !recording_ && now() - undo_.until >= 1000)
      undo_.until = INT64_MAX, say(std::string(tr(S::Deleting, s_.language)));
    return;
  }
  undo_ = {}, rowsPage_ = -1, dirty_ = true;
  if (r == services::Removal::Failed) {
    library_->hide(number, false);
    return say(std::string(tr(S::DeleteFailed, s_.language)));
  }
  if (s_.navigation == model::Navigation::Top)       // with side navigation the note simply disappears (spec 2.5)
    say(std::string(tr(S::Deleted, s_.language)) + " #" + std::to_string(number), 3000);
}
// Whatever holds a note in the background gives it back, within a few seconds.
void Application::letGo() {
  compact_.forget(0);
  if (const uint32_t n = online_.current()) online_.forget(n);
}
void Application::deleteAll() {
  cue(Step::Delete);
  std::vector<model::Note> newest;
  library_->list(0, 1, newest);
  const uint32_t last = newest.empty() ? 0 : newest[0].number;   // a recording made meanwhile is not meant
  clearing_ = true, online_.changed();               // no online work and no MP3 copy starts until the end
  server_.serve(false), link_.pause(true);           // any running sync stops first
  say(std::string(tr(S::Deleting, s_.language)));
  toHome(true);
  work([this, last] {
    letGo();
    services::Removal r = library_->removeAll(last);
    // Whatever holds a note lets go within 6 s. A recording may last as long as it wants.
    for (int i = 0; i < 60 && r == services::Removal::Busy; i += capturing_ ? 0 : 1) board_.tasks().sleep(100), r = library_->removeAll(last);
    clearing_ = false, online_.changed(), link_.pause(false);
    post([this, r] {
      server_.serve(serving_ && !radio_.active());
      clearNotice();
      rowsPage_ = -1, busyNote_ = 0, dirty_ = true;
      if (r != services::Removal::Done) say(std::string(tr(S::DeleteFailed, s_.language)));
      else if (s_.navigation == model::Navigation::Top) say(std::string(tr(S::AllDeleted, s_.language)), 3000);
    });
  });
}

// ---- Settings ----------------------------------------------------------------------

void Application::openSheet(Sheet sheet, std::optional<Item> row) {
  if (sheet == Sheet::Main) {
    services::Usage u;
    facts_.storage = cardReady_ && library_->usage(u) && u.total ? int((u.total - u.free) * 100 / u.total) : -1;
  }
  place_ = Place::Sheet, sheet_ = sheet, focus_ = -1, first_ = 0, dirty_ = true;
  if (!row) return;
  const auto v = sheetItems();
  focus_ = int(std::find(v.begin(), v.end(), *row) - v.begin());
}

void Application::settingsAction(Item item) {
  switch (item) {
    case Item::Text: cue(Step::Forward); return openSheet(Sheet::Text);
    case Item::Layout: cue(Step::Forward); return openSheet(Sheet::Layout);
    case Item::Sound: cue(Step::Forward); return openSheet(Sheet::Sound);
    case Item::Sleep: cue(Step::Forward); return openSheet(Sheet::Sleep);
    case Item::Privacy: cue(Step::Forward); return openSheet(Sheet::Privacy);
    case Item::Radio: cue(Step::Forward); return openRadio();
    case Item::Connect: cue(Step::Forward); return openConnect();
    case Item::Battery:
      cue(Step::Forward);
      place_ = back_ = Place::Battery, range_ = power::Range::SinceCharge, dirty_ = true;
      return;
    case Item::Storage:
      cue(Step::Forward);
      place_ = back_ = Place::Storage, page_ = 0, dirty_ = true;
      return;
    case Item::DeleteAll:
      if (!library_->count()) { cue(Step::Forward); return say(std::string(tr(S::NoNotes, s_.language))); }
      if (library_->state() == services::CardState::ReadOnly) return say(std::string(tr(S::NotWritable, s_.language)));
      cue(Step::Forward);
      place_ = Place::DeleteAll, focus_ = -1, dirty_ = true;
      return;
    case Item::SleepNow:
      cue(Step::Forward);
      rest(true);
      return;
    case Item::Demo: {
      const bool on = !library_->demo();
      cue(Step::Forward);
      library_->setDemo(on, utc());
      if (on) board_.store().set("demo", "1");
      else board_.store().remove("demo");
      board_.log(on ? "[Demo] on" : "[Demo] off");
      facts_.demo = on, rowsPage_ = -1, dirty_ = true;
      return say(std::string(tr(on ? S::DemoOn : S::DemoOff, s_.language)));
    }
    case Item::Reset:
      if (library_->demo()) return say(std::string(tr(S::DemoFirst, s_.language)));
      cue(Step::Forward);
      place_ = Place::Reset, focus_ = -1, dirty_ = true;
      return;
    case Item::Online:
      cue(Step::Forward);
      if (s_.consent == model::Consent::Yes) {
        if (change([](model::Settings& s) { s.consent = model::Consent::No; })) s_.consent = model::Consent::No;
        onlineProblem_ = {}, dirty_ = true;
        return online_.changed();                    // ends the running request (REQ-PRV-4)
      }
      {
        bool known;
        { Lock hold(*lock_); known = keyState_.configured; }
        if (!known) {
          // Nothing at all is set up: one step for both, instead of one explanation after the other.
          if (net_.saved) explained_ = {S::NoApiKey, S::HelpNoApiKey, 0, true};
          else explained_ = {S::SetupNeeded, S::HelpSetupNeeded, 0, true};
          back_ = Place::Sheet, place_ = Place::Explain, dirty_ = true;
          return;
        }
      }
      return ask(Place::Sheet);                      // the same information first (REQ-PRV-9)
    default: break;
  }
  model::Settings next = s_;
  if (!app::change(item, next)) return;
  if (!change([&](model::Settings& s) { app::change(item, s); })) return;
  s_ = next, dirty_ = true, rowsPage_ = -1;
  speaker_.choose(sound::Choices::from(s_));
  if (item == Item::WifiSync) connection_.setSync(s_.wifiSync);
  // A change to a sound plays an example of it (spec 3.7).
  speaker_.cue(item == Item::RecordingSounds && s_.recordingSounds ? Cue::RecordingStarts : Cue::Select);
}

// ---- Online question and reset --------------------------------------------------------

void Application::ask(Place from) {
  waiting_ = 0;
  std::vector<model::Note> notes;
  for (uint32_t at = 0; at < library_->count() && waiting_ < 999; at += 64) {
    if (!library_->list(at, 64, notes)) break;
    for (const auto& n : notes) waiting_ += n.text == model::TextState::None || n.text == model::TextState::Waiting;
  }
  back_ = from, place_ = Place::Ask, focus_ = 0, dirty_ = true;
}

void Application::answer(bool yes) {
  cue(yes ? Step::Forward : Step::Back);
  const model::Consent c = yes ? model::Consent::Yes : model::Consent::No;
  if (change([&](model::Settings& s) { s.consent = c; })) s_.consent = c;
  else say(std::string(tr(S::StorageFull, s_.language)));
  if (back_ == Place::Sheet) openSheet(Sheet::Privacy), focus_ = 0;
  else place_ = Place::Home, dirty_ = true;
  if (yes) online_.keySaved();
  online_.changed();
}

// Erases what makes this Recorder personal. The mark in the store is removed last, so that an interrupted reset
// is finished at the next start (REQ-SEC-4).
void Application::reset(bool withCard) {
  if (!board_.store().set("reset", withCard ? "card" : "device")) {
    // Without this mark an interrupted reset could not be finished at the next start. So nothing is erased.
    board_.log("[Reset] not begun: settings cannot be written");
    place_ = Place::ResetEnd, resetPartly_ = true, resetNoCard_ = !cardReady_, dirty_ = true;
    return;
  }
  say(std::string(tr(S::Erasing, s_.language)));
  place_ = Place::ResetEnd, resetPartly_ = false, resetNoCard_ = !cardReady_;
  draw();
  online_.changed();
  server_.serve(false), link_.pause(true);
  bool card = true;
  if (withCard) {
    letGo();
    card = cardReady_ && library_->eraseEverything();
    for (int i = 0; i < 60 && !card && cardReady_ && online_.current(); i++) board_.tasks().sleep(100), card = library_->eraseEverything();
  }
  else if (cardReady_) {
    // Versions until 2026-12-30 kept a weather forecast and a page of the owner's home server here.
    for (const char* old : {"forecast", "dashboard"}) library_->saveBlob(old, "");
  }
  connection_.forget();
  device_.forget();
  const bool paired = board_.bluetooth().forgetAll();
  {
    Lock hold(*lock_);
    shared_ = {}, key_.clear(), keyState_ = {};
  }
  s_ = {}, facts_ = {}, battery_ = {}, book_ = {}, undo_ = {};
  onlineProblem_ = netProblem_ = {}, askedNow_ = false, position_ = -1, rowsPage_ = -1;
  resetPartly_ = !card || !paired || !board_.store().eraseAll();
  link_.pause(false);
  board_.log(resetPartly_ ? "[Reset] incomplete" : "[Reset] done");
  clearNotice();
  if (!resetPartly_ && !resetNoCard_) {              // the same state as a new device, with a new name
    screen_.waitSettled(6000);
    board_.power().restart();
  }
  place_ = Place::ResetEnd, dirty_ = true;
}

// ---- Connect and radio -----------------------------------------------------------------

void Application::openConnect() {
  cue(Step::Forward);
  speaker_.cue(Cue::ConnectOpens);
  back_ = place_ == Place::Sheet && sheet_ == Sheet::Main ? Place::Sheet : Place::Home;
  connectOpen_ = true;
  online_.changed();                                 // cancels a transcription first (REQ-BTN-8)
  place_ = Place::Connect, dirty_ = true;
  connection_.open();
  net_ = connection_.state();
}
void Application::leaveConnect() {
  letPlaceGo();
  speaker_.cue(Cue::ConnectCloses);
  if (back_ == Place::Sheet) openSheet(Sheet::Main, Item::Connect);
  else toHome(true);
}

void Application::openRadio() {
  net_ = connection_.state();
  if (!net_.saved) {                                 // REQ-OFF-4
    explained_ = {S::NoWifiSaved, S::HelpRadioWifi, 0, true};
    back_ = Place::Sheet, place_ = Place::Explain, dirty_ = true;
    return;
  }
  place_ = Place::Radio, radioTitle_.clear(), radioWaits_ = true, radioState_ = services::RadioState::Connecting;
  radioSince_ = now(), dirty_ = true;
  if (!net_.up) connection_.tryNow();
}
void Application::playRadio() {
  if (place_ != Place::Radio) return;
  if (radioWaits_) {
    net_ = connection_.state();
    if (!net_.up) {
      if (now() - radioSince_ < 35000 && (net_.joining || now() - radioSince_ < 3000)) return;
      radioWaits_ = false;                           // no Wi-Fi: say why and go back
      const Problem why = netProblem_ ? netProblem_ : Problem{S::NoKnownWifi, S::HelpNoKnownWifi, 0, true};
      explained_ = why, back_ = Place::Sheet, place_ = Place::Explain, dirty_ = true;
      return;
    }
    radioWaits_ = false;
    server_.serve(false);                            // app sync pauses meanwhile (spec 2.9)
    work([this] {
      speaker_.lend();
      board_.bluetooth().calm(true);
      post([this] { if (place_ == Place::Radio) radio_.setLoudness(sound::gain(s_.volume)), radio_.play(station()); else speaker_.takeBack(), board_.bluetooth().calm(false); });
    });
    return;
  }
  radioTitle_.clear(), radioState_ = services::RadioState::Connecting, dirty_ = true;
  radio_.play(station());
}
// Ends what only lives in the current place. Every way out goes through here, also a lost card or a deleted note.
void Application::letPlaceGo() {
  if (place_ == Place::Playing) speaker_.stop(), playing_ = 0;
  if (place_ == Place::Connect) connection_.leave(), connectOpen_ = false, wiredUntil_ = 0, online_.changed();
  if (place_ != Place::Radio) return;
  radio_.stop();
  radioWaits_ = false;
  work([this] {
    for (int i = 0; i < 100 && radio_.active(); i++) board_.tasks().sleep(50);
    speaker_.takeBack();
    board_.bluetooth().calm(false);
    post([this] { server_.serve(serving_ && place_ != Place::Radio); });
  });
}
void Application::leaveRadio() {
  letPlaceGo();
  cue(Step::Back);
  openSheet(Sheet::Main, Item::Radio);
}

// ---- Recording, screenshots, notices --------------------------------------------------------

void Application::record(bool held) {
  if (undo_.number && !undo_.deleting) deleteNow();
  const Recorder::Refusal r = recorder_.start(held);
  if (r != Recorder::Refusal::None) {
    S word = S::Busy;
    if (r == Recorder::Refusal::NoCard) return cardTrouble();
    if (r == Recorder::Refusal::ReadOnly) word = S::NotWritable;
    if (r == Recorder::Refusal::StorageFull) word = S::StorageFull;
    if (r == Recorder::Refusal::BatteryLow) word = S::ChargeNow;
    toHome(true);
    return say(std::string(tr(word, s_.language)));
  }
  recording_ = capturing_ = true, held_ = held, let_[0] = !raw_[0], let_[1] = !raw_[1], recordedAt_ = now(), moment_ = 0, momentMs_ = 0;
  if (place_ == Place::Home) {
    position_ = -1, rowsPage_ = rowsPage_ == 0 ? 0 : -1;
  } else {
    toHome(true);
  }
  notice_.clear(), noticeUntil_ = 0, dirty_ = true;
}

void Application::screenshot() {
  speaker_.cue(Cue::Screenshot);
  if (!cardReady_) return;
  auto shot = std::make_shared<gfx::Canvas>();
  screen_.copyGlass(*shot);
  const int64_t t = utc(), local = t ? t + int64_t(device_.zone().offsetMinutes(t)) * 60 : 0;
  static const char* const labels[] = {"home", "help", "note", "menu", "playing", "details", "details", "settings", "battery", "storage",
                                       "delete-all", "online", "reset", "reset", "reset", "connect", "radio", "card", "charge", "unsupported"};
  const std::string label = labels[int(place_)];
  work([this, shot, local, label] {
    const std::string png = image::png(*shot);
    const std::string file = model::screenshotName(library_->nextScreenshot(), local, label);
    if (!library_->saveScreenshot(file, reinterpret_cast<const uint8_t*>(png.data()), png.size()))
      post([this] { say(std::string(tr(S::StorageFull, s_.language))); });
    else post([this] { shots_++; });
  });
}

void Application::say(std::string text, int64_t forMs) {
  notice_ = std::move(text), noticeUntil_ = forMs ? now() + forMs : 0, dirty_ = true;
}
void Application::clearNotice() {
  if (notice_.empty()) return;
  notice_.clear(), noticeUntil_ = 0, dirty_ = true;

}

}  // namespace app
