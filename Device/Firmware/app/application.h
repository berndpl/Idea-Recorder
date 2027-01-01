// The state machine that joins buttons, screens and services. Everything here runs on the app's own task, except
// the methods under "From other tasks", which only read shared values or leave a message.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/book.h"
#include "app/pages.h"
#include "core/input/gestures.h"
#include "core/power/battery.h"
#include "core/sound/rules.h"
#include "core/ui/screens.h"
#include "services/ble_link.h"
#include "services/connection.h"
#include "services/demo_library.h"
#include "services/device_settings.h"
#include "services/http_server.h"
#include "services/compact.h"
#include "services/online.h"
#include "services/radio.h"
#include "services/recorder.h"
#include "services/screen.h"
#include "services/speaker.h"

namespace app {

// The service console uses these numbers. Leave the old Details value unused.
enum class Place : uint8_t {
  Home, Explain, Note, Menu, Playing, Part = 6, Sheet, Battery, Storage, DeleteAll, Ask, Reset, ResetCard, ResetEnd,
  Connect, Radio, NoCard, Charge, Unsupported,
};

class Application final : public services::SyncHost, public services::OnlineHost, public services::RadioHost {
 public:
  Application(platform::Board& board, const Options& options);
  [[noreturn]] void run();

  // ---- From other tasks: the links to the Ideas app ----
  std::string name() override { return name_; }
  int battery() override { return batteryNow_; }
  std::vector<std::string> stations() override;
  int station() override;
  bool setStation(int position) override;
  std::string perspective() override;
  bool setPerspective(std::string_view id) override;
  model::Language language() override;
  bool setLanguage(model::Language language) override;
  services::KeyState key() override;
  bool setKey(std::string_view key) override;
  services::KeyCheck checkKey() override;
  bool makesInsights(const model::Note& note) override;
  services::Origin origin(const model::Note& note) override;
  bool inUse(uint32_t number, bool release) override;
  bool compactComing(uint32_t number) override { return compact_.want(number); }
  void sync(services::SyncEvent event, uint32_t number) override;
  // ---- From other tasks: the online worker ----
  model::Consent consent() override;
  std::string apiKey() override;
  bool joined() override;
  bool connect() override;
  bool allowed() override;
  int64_t idleMs() override;
  void event(const services::OnlineEvent& e) override;
  // ---- From other tasks: the radio ----
  void radio(services::RadioState state, const std::string& title) override;
  bool cueing() override;
  void mix(int16_t* samples, size_t count) override;

 private:
  // A problem in words, and the page that explains it.
  static constexpr int64_t kAgesMs = 60 * 1000;
  static constexpr int64_t kSyncFailureMs = 10 * 1000;  // a transfer can recover before it becomes a warning
  struct Problem {
    ui::S word = ui::S::Count, help = ui::S::Count;
    int64_t since = 0;
    bool seen = false;                               // explained once: Select on Record records again
    bool shown = false;                              // its words have been on Home: a press may be meant for them
    explicit operator bool() const { return word != ui::S::Count; }
  };

  // application.cpp: start, loop, time
  void start();
  [[noreturn]] void loop();
  void post(std::function<void()> message);
  void work(std::function<void()> job);              // on the worker task, in order
  int64_t now() { return board_.clock().ms(); }
  int64_t utc();
  void at(int64_t ms) { if (ms < due_) due_ = ms; }  // the loop looks again at this time
  void edges();
  void timers();
  void takeOutcome();
  void readPower(bool first);
  void cardTrouble();
  void enterHome();
  void applyConnection();
  void raise(Problem& slot, ui::S word, ui::S help);
  void onOnline(const services::OnlineEvent& e);
  void onSync(services::SyncEvent event, uint32_t number);
  bool change(const std::function<void(model::Settings&)>& edit);  // stored first, then in force

  // navigation.cpp: what a press does
  void gesture(const input::Gesture& g);
  void setTaps();
  void select();
  void next();
  void previous();
  void holdSwitch();
  void toHome(bool focusRecord);
  void step(int by);
  void openNote(uint32_t number);
  void openMenu();
  void menuAction();
  void openPart(app::Part p);
  void settingsAction(Item item);
  void openSheet(Sheet sheet, std::optional<Item> row = {});   // on the row it came from, or on none
  void ask(Place from);
  void answer(bool yes);
  void record(bool held);
  void remove();
  void undo();
  void deleteNow();
  void letGo();
  void deleteAll();
  void reset(bool withCard);
  void screenshot();
  void openConnect();
  void leaveConnect();
  void openRadio();
  void playRadio();
  void leaveRadio();
  void letPlaceGo();
  void cue(sound::Step s) { speaker_.cue(sound::cueFor(s)); }
  void say(std::string text, int64_t forMs = 0);     // a notice; 0: until the next press
  void clearNotice();
  std::vector<ui::S> menuRows() const;
  void showTranslation(uint32_t number);
  std::vector<ui::S> menu();
  std::vector<Item> sheetItems() const { return items(sheet_, s_); }

  // views.cpp: state to screen
  void draw(services::Screen::Change change = services::Screen::Change::Small);
  void view(ui::Chrome& chrome, ui::Body& body);
  ui::Context context();
  ui::Home homeView();
  bool loadHome(int page);
  std::string barText();
  const Problem* pendingProblem() const;
  ui::S problemWord() const;
  std::vector<ui::Point> points(power::Range range, int64_t& begin, int64_t& end);

  // rest.cpp: sleep, its picture and timer wakes
  void restIfIdle();
  bool rest(bool byUser);                            // returns only if a press cancelled it
  void timerWake();
  ui::Body sleepPicture();
  void saveBattery();
  [[noreturn]] void sleepNow();
  bool pressed();                                    // a button went down since the last look

  // cable.cpp: the Ideas app on a Mac, over USB
  std::string cable(std::string_view line);
  std::string answered(std::function<std::string()> make, int64_t limitMs, const char* late);
  std::string wiredOpen();
  std::string wiredDone();
  void wiredTimer();

  // diagnostics.cpp: development images only
  std::string command(std::string_view line);
  std::string obey(std::string_view line);
  std::string makeNotes(std::string_view amount);
  std::string viewCommand(std::string_view what);
  void trace(int64_t edge, const std::string& what, int64_t took);

  platform::Board& board_;
  const Options options_;
  std::string name_;
  std::unique_ptr<platform::Mutex> lock_, changing_, messagesLock_;
  std::unique_ptr<platform::Signal> wake_, workWake_;
  std::vector<std::function<void()>> messages_, jobs_;
  std::atomic<int> working_{0};

  // Shared with other tasks, under lock_.
  model::Settings shared_;
  std::string key_;
  services::KeyState keyState_;

  // Services, in the order in which they depend on each other.
  std::unique_ptr<services::Library> card_;          // the owner's notes: what syncs, goes online and gets an MP3 copy
  std::unique_ptr<services::DemoLibrary> library_;  // what the Recorder shows, plays and records: the card, or Demo
  services::Screen screen_;
  services::Speaker speaker_;
  services::Recorder recorder_;
  services::DeviceSettings device_;
  services::Connection connection_;
  services::HttpServer server_;
  services::BleLink link_;
  services::Online online_;
  services::Compact compact_;
  services::Radio radio_;

  // The app's own copies, only on its task.
  model::Settings s_;
  Facts facts_;
  timing::Zone zone_;
  power::Battery battery_;
  std::atomic<int> batteryNow_{-1};
  std::atomic<int64_t> lastPress_{-1};
  std::atomic<bool> connectOpen_{false}, clearing_{false}, low_{false}, capturing_{false}, resting_{false};
  std::atomic<uint32_t> playing_{0};
  sound::ComputerWatch computer_;
  sound::SyncWatch syncWatch_;
  services::ConnectionState net_;

  input::Recognizer recognizer_;
  int64_t chainUntil_ = 0;                           // a second press until then still belongs to a double-tap
  // Which button is which follows a change of Orientation only once both are up and no second tap can come any more: the
  // bounce and the double-tap of the press that changed it still belong to the old role.
  bool isSwitch(const platform::ButtonEdge& e);
  model::Orientation hands_{};
  int64_t upAt_[2] = {-1000, -1000};                             // when each was last released, to tell bounce from a press
  bool raw_[2] = {};                                 // Select, Switch as the hand holds them
  std::vector<platform::ButtonEdge> injected_;
  std::atomic<bool> asked_{false};                   // a command came over USB (development image)
  int64_t due_ = 0;
  bool dirty_ = true, large_ = false;

  int shots_ = 0;                                    // screenshots since the start, for STATUS?
  Place place_ = Place::Home;
  int position_ = -1;                                // on Home: -1 Record, then the notes, then Settings
  bool onSettings() const { return position_ == int(total_); }
  bool awaitingHeroTopic(const model::Note& note) const {
    return (!homeVisual_ || homeVisual_->seed != note.number) &&
           note.text != model::TextState::NoSpeech && note.text != model::TextState::Failed;
  }
  int homePageIndex(const ui::HomePlan& plan) const {
    return onSettings() ? ui::homePages(plan, total_) - 1 : ui::homePage(plan, position_);
  }
  int focus_ = -1;                                   // in lists: -1 the arrow
  ui::S menuRow_ = ui::S::Back;                      // in the note menu: the focused row itself
  int first_ = 0;                                    // first visible row
  int page_ = 0;
  int notePage_ = 0;                                 // where Back from the note menu returns
  Sheet sheet_ = Sheet::Main;
  Book book_;
  app::Part part_ = app::Part::Transcript;
  std::vector<std::string> lines_;
  bool fromHome_ = false;                            // a note without text opened on its menu
  Place back_ = Place::Home;                         // where an explanation, Connect or a question returns to
  Problem explained_;
  int64_t wiredUntil_ = 0;                           // Connect was opened over the cable, and closes then; 0: it was not

  std::string notice_;
  int64_t noticeUntil_ = 0;
  Problem netProblem_, onlineProblem_;
  int64_t brokenAt_ = 0;                             // a sync that stopped by itself
  bool wasUp_ = false;                               // Wi-Fi was there since the start

  // Home rows as last read.
  std::vector<model::Note> rows_;
  std::optional<ui::TopicPicture> homeVisual_;
  bool homeVisualInitialized_ = false;
  int rowsPage_ = -1;
  uint32_t rowsRevision_ = 0, total_ = 0;
  model::Settings rowsFor_;

  // A recording from the press to its result.
  bool recording_ = false, held_ = false, let_[2] = {}, lit_ = false;
  int64_t recordedAt_ = 0;
  uint32_t moment_ = 0, momentMs_ = 0;
  int64_t agesAt_ = 0;                               // Home shows how old notes are: when to look again
  uint32_t savedNote_ = 0;                           // opens by itself when its text arrives, until a press

  struct Undo { uint32_t number = 0; int64_t created = 0, until = 0; int position = 0; bool deleting = false; } undo_;

  uint32_t busyNote_ = 0, syncNote_ = 0;
  ui::S busyWord_ = ui::S::Transcribing;
  bool onlineBusy_ = false;
  int64_t syncUntil_ = 0;

  power::Range range_ = power::Range::SinceCharge;
  int64_t nextPower_ = 0, nextLevel_ = 0, nextLow_ = 0, nextCard_ = 0, nextTidy_ = 0, unsafe_ = 0;
  int64_t switchHeld_ = 0;                           // Connect: leaves after 0.6 s
  bool askedNow_ = false;                            // the online question was shown since waking
  bool cardReady_ = false, foreign_ = false;
  services::RadioState radioState_ = services::RadioState::Stopped;
  std::string radioTitle_;
  bool radioWaits_ = false, serving_ = false;
  int64_t radioSince_ = 0;
  sound::CueStream radioCue_;                        // owned by the radio's task
  bool resetPartly_ = false, resetNoCard_ = false;
  uint32_t waiting_ = 0;                             // notes without text, for the online question

  // Sleep.
  bool wasLow_ = false, pressed_ = false;

  std::atomic<bool> perf_{false};
  std::atomic<int64_t> perfEdge_{0};
  gfx::Canvas canvas_;
};

}  // namespace app
