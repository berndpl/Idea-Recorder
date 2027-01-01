// What each state looks like, as data for core/ui. Nothing here changes the state, except what is read once and kept.
#include <algorithm>

#include "app/application.h"
#include "core/model/insights_json.h"
#include "core/radio/stations.h"
#include "core/text/text.h"
#include "core/ui/format.h"
#include "platform/build.h"

namespace app {

using platform::Lock;
using ui::S;
using ui::tr;

namespace {
std::string str(S s, model::Language l) { return std::string(tr(s, l)); }
int pagesOf(int rows, int visible) { return std::max(1, (rows + visible - 1) / std::max(1, visible)); }
}  // namespace

const Application::Problem* Application::pendingProblem() const {
  if (recording_ || !notice_.empty()) return nullptr;
  const Problem* newest = nullptr;
  for (const Problem* p : {&netProblem_, &onlineProblem_})
    if (*p && !p->seen && (!newest || p->since > newest->since)) newest = p;
  return newest;
}

ui::S Application::problemWord() const {
  const Problem* problem = pendingProblem();
  return problem ? problem->word : S::Count;
}

ui::Context Application::context() {
  zone_ = device_.zone();
  ui::Context c;
  c.settings = s_;
  c.status.battery = battery_.known() ? battery_.percent() : 0;
  c.status.charging = battery_.charging(), c.status.computer = battery_.computer();
  c.status.wifi = net_.up, c.status.bluetooth = net_.appLinked;
  c.status.sync = syncUntil_ != 0;
  c.utc = utc();
  c.now = c.utc ? c.utc + int64_t(zone_.offsetMinutes(c.utc)) * 60 : 0;
  return c;
}

void Application::draw(services::Screen::Change change) {
  ui::Context c = context();
  ui::Chrome chrome;
  ui::Body body;
  view(chrome, body);
  if (const auto* home = std::get_if<ui::Home>(&body)) {     // the row says it, so the status area need not
    agesAt_ = now() + kAgesMs;
    const auto shown = [&](uint32_t n) { return std::any_of(home->notes.begin(), home->notes.end(), [&](const auto& x) { return x.number == n; }); };
    if (home->busyNote && home->busyNote != home->processingNote && home->busy == S::Syncing && shown(home->busyNote))
      c.status.sync = false;
  }
  canvas_.clear();
  ui::draw(canvas_, c, chrome, body);
  screen_.show(canvas_, ui::turn(s_), change);
  dirty_ = false, large_ = false;
}

// The rows of one page, read again only when something about them has changed.
bool Application::loadHome(int page) {
  const uint32_t revision = library_->revision();
  if (rowsPage_ == page && rowsRevision_ == revision) return true;
  const ui::HomePlan plan = ui::homePlan(s_);
  total_ = library_->count();
  rows_.clear();
  const bool preview = plan.hero && page == 0;
  const int from = ui::homeStart(plan, page), count = page ? plan.later : preview ? 1 : plan.first;
  if (uint32_t(from) < total_ && !library_->list(uint32_t(from), uint32_t(count), rows_)) return rowsPage_ = -1, false;
  if (preview) {
    const auto readTopic = [&](const model::Note& note) {
      std::string json;
      if (!note.insights || !library_->readText(note.number, services::Part::Insights, json, model::kInsightsBytes)) return false;
      auto insights = model::insightsFromJson(json);
      if (!insights || insights->center.empty()) return false;
      homeVisual_ = ui::TopicPicture{std::move(*insights), note.number};
      return true;
    };
    if (rows_.empty()) {
      homeVisual_.reset();
    } else if (!readTopic(rows_.front())) {
      // Hold the shown picture until the newest note has a topic. On cold start, find the last ready picture.
      model::Note shown;
      if (homeVisual_ && (!library_->find(homeVisual_->seed, shown) || !shown.insights)) {
        homeVisual_.reset();
        homeVisualInitialized_ = false;
      }
      constexpr uint32_t batch = 20;
      for (uint32_t at = 1; !homeVisualInitialized_ && !homeVisual_ && at < total_; at += batch) {
        std::vector<model::Note> older;
        if (!library_->list(at, batch, older) || older.empty()) break;
        if (std::any_of(older.begin(), older.end(), readTopic)) break;
      }
    }
    homeVisualInitialized_ = true;
  }
  rowsPage_ = page, rowsRevision_ = revision;
  return true;
}

// The words over the Record cell: a recording, a result or a new problem.
std::string Application::barText() {
  const model::Language l = s_.language;
  if (recording_) {
    if (moment_) return str(S::Moment, l) + " " + std::to_string(moment_) + " " + ui::duration(momentMs_ / 1000);
    return str(S::Recording, l);
  }
  if (!notice_.empty()) return notice_;
  const S problem = problemWord();
  return problem == S::Count ? std::string() : str(problem, l);
}

ui::Home Application::homeView() {
  const ui::HomePlan plan = ui::homePlan(s_);
  if (plan.hero && recording_) {
    ui::Home h;
    h.recording = h.hideTopicText = true;
    h.visual = homeVisual_;
    return h;
  }
  total_ = library_->count();
  position_ = std::min(position_, int(total_) - (undo_.number ? 1 : 0));
  const int page = homePageIndex(plan);
  ui::Home h;
  if (!loadHome(page)) loadHome(page);               // one more try; then the rows stay empty and the card check follows
  h.total = total_, h.page = page, h.notes = rows_;
  if (plan.hero && page == 0) {
    h.visual = homeVisual_;
    h.hideTopicText = !h.notes.empty() && awaitingHeroTopic(h.notes.front());
  }
  h.focus = undo_.number && !undo_.deleting ? -2 : position_ < 0 ? -1 : onSettings() ? int(rows_.size()) : position_ - ui::homeStart(plan, page);
  h.busyNote = syncUntil_ && syncNote_ ? syncNote_ : busyNote_;
  h.busy = syncUntil_ && syncNote_ ? S::Syncing : busyWord_;
  if (!recording_ && (busyWord_ == S::Transcribing || busyWord_ == S::Summarizing)) {
    h.processingNote = busyNote_;
    h.summarizing = busyWord_ == S::Summarizing;
  }
  return h;
}

std::vector<ui::Point> Application::points(power::Range range, int64_t& begin, int64_t& end) {
  std::vector<ui::Point> v;
  const int64_t t = utc();
  for (const auto& r : battery_.history(range, t)) v.push_back({r.utc, r.percent});
  end = t;
  begin = range == power::Range::Day ? t - 86400 : range == power::Range::Week ? t - 7 * 86400 : v.empty() ? t : v.front().t;
  return v;
}

void Application::view(ui::Chrome& chrome, ui::Body& body) {
  using ui::Select;
  using ui::Switch;
  const model::Language l = s_.language;
  const bool top = s_.navigation == model::Navigation::Top;
  chrome.notice = place_ == Place::Unsupported ? std::string() : notice_;

  const auto scroll = [&](int at, int rows, bool footer = false) {  // keeps the focused row in sight
    const int visible = ui::visibleRows(s_, false, footer);
    if (at < first_) first_ = at;
    if (at >= first_ + visible) first_ = at - visible + 1;
    chrome.pages = pagesOf(rows, visible), chrome.page = std::min(chrome.pages - 1, (std::max(0, first_) + visible - 1) / visible);
  };
  const auto message = [&](S title, std::vector<S> lines) {
    ui::Message m;
    m.title = tr(title, l);
    for (S s : lines) m.body.emplace_back(tr(s, l));
    return m;
  };

  switch (place_) {
    case Place::Home: {
      ui::Home h = homeView();
      const ui::HomePlan plan = ui::homePlan(s_);
      chrome.page = h.page, chrome.pages = ui::homePages(plan, h.total);
      const std::string bar = barText();
      if (top) {
        if (recording_ || !notice_.empty()) chrome.notice = bar;
        else chrome.notice = ui::cased(bar, s_);         // unread warnings use the top notice
        if (recording_) h.focus = -2;                  // one black box is enough: the header has it
      } else {
        chrome.notice.clear();
        if (h.page == 0) h.bar = bar;
        else chrome.notice = bar;
      }
      if (recording_) {
        chrome.select = Select::Stop;
        chrome.other = Switch::Moment;
      } else if (undo_.number && !undo_.deleting) {
        chrome.select = Select::Undo;
        chrome.other = Switch::Confirm;
      } else {
        chrome.select = h.focus >= 0 ? Select::Open : problemWord() != S::Count ? Select::Explain : Select::Record;
        chrome.other = onSettings() ? Switch::First : Switch::Next;
      }
      body = std::move(h);
      return;
    }
    case Place::Explain: {
      ui::Message m = message(explained_.word, {explained_.help});
      m.body.emplace_back(tr(S::NotesAreSafe, l));
      chrome.select = Select::Back;
      body = std::move(m);
      return;
    }
    case Place::Note: {
      const bool picture = book_.picture();
      const int text = page_ - (picture ? 1 : 0);
      chrome.page = page_, chrome.pages = (picture ? 1 : 0) + book_.scroll.pages();
      chrome.select = page_ + 1 < chrome.pages ? Select::Next : Select::Finish, chrome.other = Switch::Menu;
      if (text < 0) {
        ui::Picture p;
        p.insights = *book_.insights, p.seed = book_.note.number, p.seconds = book_.note.seconds();
        std::copy(std::begin(book_.note.wave), std::end(book_.note.wave), p.wave);
        body = std::move(p);
        return;
      }
      ui::Reading r;
      std::copy(std::begin(book_.note.wave), std::end(book_.note.wave), r.wave);
      r.seconds = book_.note.seconds(), r.number = book_.note.number, r.lines = lines_;
      if (book_.note.translated()) r.language = book_.note.language;
      body = std::move(r);
      return;
    }
    case Place::Menu:
    case Place::Playing: {
      ui::List list;
      const auto rows = menu();
      for (S s : rows) list.rows.push_back({ui::label(s, s_), {}});
      if (book_.note.text == model::TextState::NoSpeech) list.footer = str(S::NoSpeech, l);
      list.focus = focus_;
      scroll(focus_, int(rows.size()), !list.footer.empty());
      list.first = first_;
      const S row = rows[size_t(focus_)];
      chrome.select = place_ == Place::Playing ? Select::Stop : row == S::Back ? Select::Back : row == S::Play ? Select::Play
                      : row == S::Delete ? Select::Finish : Select::Open;
      chrome.other = place_ == Place::Playing ? Switch::None : focus_ + 1 == int(rows.size()) ? Switch::First : Switch::Next;
      body = std::move(list);
      return;
    }
    case Place::Part: {
      if (part_ == Part::Topic) {
        ui::Picture p;
        p.insights = *book_.insights, p.seed = book_.note.number, p.header = false;
        chrome.select = Select::Back;
        body = std::move(p);
        return;
      }
      ui::Reading r;
      r.heading = ui::label(app::name(part_, book_.note), s_), r.lines = lines_;
      chrome.title = r.heading;
      chrome.page = page_, chrome.pages = std::max(1, book_.scroll.pages());
      chrome.select = chrome.pages == 1 ? Select::Back : page_ + 1 < chrome.pages ? Select::Next : Select::Finish;
      chrome.other = chrome.pages == 1 ? Switch::None : Switch::Menu;
      body = std::move(r);
      return;
    }
    case Place::Sheet: {
      ui::List list;
      facts_.battery = battery_.known() ? battery_.percent() : -1;
      facts_.demo = library_->demo();
      facts_.network = net_.up ? net_.network : !net_.saved ? str(S::NoWifiSaved, l) : net_.joining ? str(wasUp_ ? S::Reconnecting : S::Connecting, l)
                       : netProblem_ ? std::string(tr(netProblem_.word, l)) : str(S::Offline, l);
      facts_.brief = net_.up || net_.saved ? std::string() : l == model::Language::German ? ui::cased("Keins", s_) : ui::cased("No Wi-Fi", s_);
      const auto rows = sheetItems();
      for (Item i : rows) list.rows.push_back(row(i, s_, facts_));
      list.focus = focus_;
      list.notes.push_back(str(S::HoldForHome, l));
      scroll(focus_ + 1, int(rows.size()) + 1);      // Back comes before the settings.
      if (sheet_ == Sheet::Main && focus_ + 1 == int(rows.size())) first_++;   // room for the hint below the last row
      list.first = first_;
      withBack(list, s_);
      chrome.title = ui::cased(title(sheet_, l), s_);
      const Item item = focus_ < 0 ? Item::Text : rows[size_t(focus_)];
      const bool opens = item <= Item::DeleteAll || item == Item::Reset || item == Item::SleepNow;
      chrome.select = focus_ < 0 ? Select::Back : opens ? Select::Open : Select::Change;
      chrome.other = focus_ + 1 == int(rows.size()) ? Switch::First : Switch::Next;
      body = std::move(list);
      return;
    }
    case Place::Battery: {
      ui::BatteryPage p;
      p.percent = battery_.percent(), p.millivolts = battery_.millivolts();
      const auto left = battery_.timeLeft();
      const std::string d = ui::named(" d", s_), h = ui::named(" h", s_);
      p.left = !left ? "~?" + d : *left >= 2 * 86400 ? "~" + std::to_string(*left / 86400) + d : "~" + std::to_string(std::max<int64_t>(1, *left / 3600)) + h;
      const int64_t t = utc();
      if (!t) p.empty = ui::label(S::TimeNotSet, s_);
      else p.points = points(range_, p.begin, p.end);
      // One point is no line yet, and readings of less than an hour make no curve.
      if (t && p.points.size() < 2) p.empty = ui::label(S::NoHistory, s_);
      else if (t && p.points.back().t - p.points.front().t < 3600) p.empty = ui::label(S::Estimating, s_);
      p.from = t && range_ == power::Range::Day ? ui::clockTime(p.begin + int64_t(zone_.offsetMinutes(p.begin)) * 60) : t ? ui::shortDate(p.begin + int64_t(zone_.offsetMinutes(p.begin)) * 60) : "";
      if (t && !zone_.set()) p.from += " UTC";
      chrome.title = ui::label(S::Battery, s_), chrome.page = int(range_), chrome.pages = 3;
      chrome.select = Select::Back, chrome.other = Switch::Other;
      body = std::move(p);
      return;
    }
    case Place::Storage: {
      services::Usage u;
      const bool known = library_->usage(u);
      chrome.title = ui::label(S::Storage, s_), chrome.page = page_, chrome.pages = 2;
      chrome.select = Select::Back, chrome.other = Switch::Other;
      if (!page_) {
        ui::StoragePage p;
        if (known) {
          p.used = u.total - u.free, p.total = u.total;
          const uint64_t parts[5] = {u.recordings, u.generated, u.screenshots, u.other, u.free};
          std::copy(parts, parts + 5, p.parts);
        }
        body = p;
        return;
      }
      ui::CardPage p;
      const platform::CardInfo card = library_->card();
      p.rows = {{ui::label(S::CardType, s_), known && card.type[0] ? card.type : "?"}, {ui::label(S::Card, s_), known ? ui::bytes(card.bytes) : "?"},
                {ui::label(S::VolumeSize, s_), known ? ui::bytes(u.total) : "?"}, {ui::label(S::Free, s_), known ? ui::bytes(u.free) : "?"}};
      // A new card loses a little to its file system, so only a clear gap means that a part of it is unused.
      const S status = !known ? S::CardUnread : u.free < std::max<uint64_t>(u.total / 20, std::min<uint64_t>(50000000, u.total / 4)) ? S::CardFull
                  : card.bytes && u.total < card.bytes / 10 * 9 ? S::CardSmaller : S::CardOk;
      p.warning = status != S::CardOk;
      p.hint = tr(status, l);
      if (!p.warning) p.hint = ui::cased(p.hint, s_);
      body = std::move(p);
      return;
    }
    case Place::DeleteAll: {
      ui::List list;
      const uint32_t n = library_->count();
      list.rows = {{ui::label(S::DeleteAll, s_), {}}};
      list.notes = {std::to_string(n) + " " + ui::label(n == 1 ? S::NoteCount : S::NotesCount, s_), ui::label(S::AudioAndText, s_)};
      list.secondaryNotes = false;  // Keep the scope of deletion prominent.
      list.apart = true, list.focus = focus_;
      withBack(list, s_);
      chrome.title = ui::label(S::DeleteAll, s_) + "?";
      chrome.select = focus_ < 0 ? Select::Back : Select::Finish, chrome.other = focus_ < 0 ? Switch::Next : Switch::First;
      body = std::move(list);
      return;
    }
    case Place::Ask: {
      ui::Message m = message(S::AskOnline, {S::AskOnlineBody});
      std::string rest;
      if (waiting_) rest = std::to_string(waiting_) + (waiting_ >= 999 ? "+ " : " ") + str(waiting_ == 1 ? S::AskWaitingOne : S::AskWaiting, l) + " ";
      m.body.push_back(rest + str(S::AskAccount, l) + " " + str(S::AskChange, l));
      m.choices = {ui::label(S::No, s_), ui::label(S::Yes, s_)}, m.focus = focus_;
      chrome.select = Select::Open, chrome.other = focus_ ? Switch::First : Switch::Next;
      body = std::move(m);
      return;
    }
    case Place::Reset:
    case Place::ResetCard: {
      const bool card = place_ == Place::ResetCard;
      ui::Message m = card ? message(S::EraseCard, {S::EraseCardBody}) : message(S::ResetTitle, {S::ResetErases, cardReady_ ? S::ResetKeeps : S::ResetNoCard});
      if (card) m.choices = {ui::label(S::KeepCard, s_), ui::label(S::EraseAll, s_)};
      else m.choices = {ui::label(S::Reset, s_)};
      m.choices.insert(m.choices.begin(), ui::label(S::Back, s_)), m.focus = focus_ + 1;
      chrome.title = ui::label(S::Reset, s_);
      const bool erases = focus_ == (card ? 1 : 0);    // X, as on every other choice that cannot be taken back
      chrome.select = focus_ < 0 ? Select::Back : erases ? Select::Finish : Select::Open;
      chrome.other = erases ? Switch::First : Switch::Next;
      body = std::move(m);
      return;
    }
    case Place::ResetEnd: {
      const bool running = !notice_.empty();
      chrome.notice.clear();
      ui::Message m = message(running ? S::Erasing : resetPartly_ ? S::ResetPartly : S::ResetNoCard, {});
      m.centered = true;
      if (!running) chrome.select = Select::Back;
      body = std::move(m);
      return;
    }
    case Place::Connect: {
      using connect::Screen;
      using connect::Trouble;
      ui::Message m;
      switch (net_.screen) {
        case Screen::Waiting: m = message(S::OpenIdeas, {S::OpenIdeasHelp}); break;
        case Screen::Paired: m = message(S::PairedTitle, {S::PairedHelp, S::SharedNotice}); break;
        case Screen::Joining: m = message(S::JoiningWifi, {}); m.body.push_back(net_.name); break;
        case Screen::Connected: m = message(S::Connected, {}); m.body = {net_.name.empty() ? net_.network : net_.name, str(net_.appLinked ? S::AppLinked : S::AppNotLinked, l)}; break;
        case Screen::Problem:
          switch (net_.trouble) {
            case Trouble::Password: m = message(S::WifiRefused, {S::JoinRefused}); break;
            case Trouble::NotFound: m = message(S::NoKnownWifi, {S::JoinNotFound}); break;
            case Trouble::NoAnswer: m = message(S::WifiNoAnswer, {S::JoinNoAnswer}); break;
            case Trouble::Invalid: m = message(S::WifiRefused, {S::InvalidInput}); break;
            default: m = message(S::WifiError, {S::JoinError}); break;
          }
          if (!net_.name.empty() && net_.trouble != Trouble::Invalid) m.body.insert(m.body.begin(), net_.name);
          break;
      }
      if (board_.supportsDiskMode() && board_.power().read().computer) m.footer = str(S::DiskModeHint, l);
      chrome.title = ui::label(S::Connect, s_), chrome.select = Select::Back;
      body = std::move(m);
      return;
    }
    case Place::Radio: {
      using services::RadioState;
      ui::RadioPage p;
      p.station = radio::kStation[station()].name, p.volume = s_.volume;
      switch (radioState_) {
        case RadioState::Playing: p.title = radioTitle_; break;
        case RadioState::Buffering: p.title = tr(S::Buffering, l); break;
        case RadioState::StationUnavailable: p.title = tr(S::StationUnavailable, l); break;
        case RadioState::Failed: p.title = tr(S::RadioFailed, l); break;
        default: p.title = tr(S::Connecting, l); break;
      }
      chrome.title = ui::label(S::Radio, s_), chrome.select = Select::Stop, chrome.other = Switch::Volume;
      body = std::move(p);
      return;
    }
    case Place::NoCard:
      if (foreign_) {
        ui::Message m = message(S::ForeignCard, {S::ForeignCardBody});
        m.centered = true;
        body = std::move(m);
      } else {
        body = ui::NoCard{str(S::InsertCard, l)};
      }
      return;
    case Place::Charge: {
      ui::Charge p;
      chrome.notice.clear();                         // nothing may cover why it goes to sleep
      p.percent = battery_.percent();
      p.points = points(power::Range::SinceCharge, p.begin, p.end);
      body = std::move(p);
      return;
    }
    case Place::Unsupported: {
      ui::Message m = message(S::UnsupportedTitle, {});
      m.body.push_back(str(S::UnsupportedBody, l) + " " + notice_);
      m.centered = true;
      body = std::move(m);
      return;
    }
  }
}

}  // namespace app
