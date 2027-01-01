#include "app/selftest.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstdlib>

#include "core/text/text.h"
#include "services/card_look.h"

namespace selftest {
namespace {

constexpr int64_t kAnswerMs = 45000;                 // for a person who has to look, listen or press
constexpr int64_t kOffMs = 15 * 60000;               // afterwards the board sleeps, to spare the battery
constexpr int kRate = 16000;

struct NoEvents final : platform::BluetoothEvents {
  void connected(int) override {}
  void disconnected(int) override {}
  void paired(int, bool) override {}
  void written(int, platform::Characteristic, std::string_view) override {}
  std::string valueOf(int, platform::Characteristic) override { return {}; }
};

class Test {
 public:
  Test(platform::Board& b, app::Console* console) : b_(b) {
    if (console) console->attach([this](std::string_view line) { return hear(line); });
  }

  [[noreturn]] void all() {
    memory(), screen(), buttons(), power(), battery(), clock(), card(), light(), microphone(), speaker(), wifi(), bluetooth();
    const bool disk = failed_.empty() && card_ == "files" && b_.supportsDiskMode();
    page(failed_.empty() ? "All parts work" : "Not all right",
         disk ? "Card holds files. Press the upper button for USB Disk."
              : (failed_.empty() ? std::string("The computer shows what comes next.") : "Failed: " + failed_ + ". The computer shows what to do."),
         disk ? "USB Disk" : "", "");
    for (const int64_t end = now() + kOffMs; now() < end;) {
      b_.log("[Test] DONE pass=" + std::to_string(passes_) + " fail=" + std::to_string(fails_) + " card=" + card_);
      if (disk) {
        if (press(2000) == 1) b_.restartInDiskMode();
      } else b_.tasks().sleep(2000);
    }
    b_.panel().sleep();
    for (;;) b_.power().sleep(0);                    // the loop is for the compiler: a virtual call may return
  }

 private:
  int64_t now() { return b_.clock().ms(); }
  void result(const std::string& part, bool ok, const std::string& words) {
    b_.log("[Test] " + part + (ok ? " PASS " : " FAIL ") + words);
    if (ok) return void(passes_++);
    fails_++, failed_ += (failed_.empty() ? "" : ", ") + part;
  }
  std::string hear(std::string_view line) {
    int64_t t = 0;
    if (!line.starts_with("TIME ") || std::from_chars(line.data() + 5, line.data() + line.size(), t).ec != std::errc() || t < 1700000000) return "ERR";
    return time_ = t, "OK";
  }

  // A page: words, and beside each button what it means now, with an arrow to the button. Presses made before the page
  // are dropped; a press during its refresh counts, because the words show before the refresh ends.
  bool page(const std::string& title, const std::string& words, const char* upper, const char* lower, platform::Refresh kind = platform::Refresh::Full) {
    gfx::Canvas& c = canvas_;                         // 5 KB: not on the stack
    c.clear();
    c.outline({0, 0, gfx::kSize, gfx::kSize});
    c.text(10, 26, title, font::title_m, gfx::Ink::Black);
    // Held in Down, the buttons are on the left, as in the default Navigation::Left of a new Recorder.
    const auto hint = [&](const char* s, int y) {
      if (!*s) return;
      for (int i = 0; i < 6; i++) c.line(4 + i, y - 7 - i, 4 + i, y - 7 + i, gfx::Ink::Black);
      c.text(14, y, s, font::strong, gfx::Ink::Black);
    };
    clear();
    hint(upper, 52), hint(lower, 188);
    int y = 78;
    for (const text::Line& l : text::wrap(words, font::barlow_m, 180)) {
      c.text(10, y, std::string_view(words).substr(l.start, l.length), font::barlow_m, gfx::Ink::Black), y += 20;
      if (y > 170) break;
    }
    gfx::rotate(c, gfx::Turn::Half, turned_);        // as a new Recorder is held: Down (model::Settings)
    return b_.panel().show(turned_, kind);
  }
  // Upper and lower as the Recorder is held in Down: the board's lower button is then on top.
  static bool upperInHand(const platform::ButtonEdge& e) { return e.lower; }
  // Contacts bounce, also when let go: the press is over after 60 ms without an edge.
  void released() {
    const int64_t end = now() + 5000;
    bool down = true;
    for (int64_t last = now(); now() < end && (down || now() < last + 60); b_.tasks().sleep(10))
      for (platform::ButtonEdge e; b_.buttons().poll(e);) down = e.down, last = now();
  }
  void clear() { for (platform::ButtonEdge e; b_.buttons().poll(e);) {} }
  // 1: upper, 0: lower, -1: nobody pressed.
  int press(int64_t limit = kAnswerMs) {
    for (const int64_t end = now() + limit; now() < end; b_.tasks().sleep(20))
      for (platform::ButtonEdge e; b_.buttons().poll(e);) if (e.down) return released(), upperInHand(e) ? 1 : 0;
    return -1;
  }
  void ask(const std::string& part, const std::string& title, const std::string& question, const std::string& good) {
    b_.log("[Ask] " + question + " Upper button: yes. Lower button: no.");
    page(title, question, "Yes", "No");
    const int a = press();
    result(part, a == 1, a == 1 ? good : a == 0 ? "you answered no" : "no answer within 45 seconds");
  }

  void memory() {
    const platform::MemoryState m = b_.memory();
    constexpr size_t kBytes = 1 << 20;
    auto* p = static_cast<uint32_t*>(b_.allocate(kBytes));
    bool same = p != nullptr;
    for (uint32_t i = 0; same && i < kBytes / 4; i++) p[i] = i * 2654435761u;
    for (uint32_t i = 0; same && i < kBytes / 4; i++) same = p[i] == i * 2654435761u;
    const bool ok = same && m.values[6] >= 4u << 20 && m.values[0] >= 60000;
    result("memory", ok, std::to_string(m.values[0] / 1024) + " KB internal and " + std::to_string(m.values[6] / 1024) + " KB external free" + (same ? "" : "; the external memory gives back wrong values"));
  }
  void screen() {
    gfx::Canvas& c = canvas_;
    c.fill({0, 0, 200, 200}, gfx::Fill::Black);
    if (!b_.panel().show(c, platform::Refresh::Full)) return result("screen", false, "the screen does not answer");
    ask("screen", "Screen", "Is there a thin frame along all four edges, and is this text sharp?", "seen");
  }
  void buttons() {
    std::string words;
    for (const bool lower : {false, true}) {
      const std::string which = lower ? "lower" : "upper";
      b_.log("[Ask] Press the " + which + " button.");
      page("Buttons", "Press the " + which + " button.", lower ? "" : "Press", lower ? "Press" : "");
      const int a = press();
      if (a != (lower ? 0 : 1)) words += (words.empty() ? "" : ", ") + which + (a < 0 ? ": not pressed" : ": the other one arrived");
    }
    result("buttons", words.empty(), words.empty() ? "both, and not mixed up" : words);
  }
  void power() {
    const std::string missing = b_.power().missing();
    const platform::PowerState p = b_.power().read();
    result("power", missing.empty() && p.computer, !missing.empty() ? "missing: " + missing : p.computer ? "attached to a computer" : "the USB connection is not noticed");
  }
  void battery() {
    int low = 1 << 30, high = 0;
    for (int i = 0; i < 10; i++) {
      const int mv = b_.power().read().millivolts;
      low = std::min(low, mv), high = std::max(high, mv);
      b_.tasks().sleep(50);
    }
    // One lithium cell: empty at about 3.0 V, full at 4.2 V. Without a battery the charger's output swings.
    const bool ok = low >= 3000 && high <= 4350 && high - low <= 150;
    result("battery", ok, std::to_string(low) + " to " + std::to_string(high) + " mV" + (ok ? "" : "; expected 3000 to 4350 and steady"));
  }
  void clock() {
    if (const int64_t t = time_) b_.clock().setUtc(t + 1);
    int64_t a = 0, z = 0;
    const bool had = b_.clock().utc(a);
    const int64_t at = now();
    b_.tasks().sleep(3000);
    const bool has = b_.clock().utc(z);
    const int64_t went = z - a, real = (now() - at + 500) / 1000;
    const bool ok = had && has && std::llabs(went - real) <= 1;
    result("clock", ok, !had ? "never set; run this test with tools/deploy.py, which sends the time" : ok ? "runs" : "counted " + std::to_string(went) + " s in " + std::to_string(real) + " s");
  }
  void card() {
    platform::CardInfo info;
    if (!b_.card().open(info)) return result("card", false, "no card, or it does not answer. Insert a FAT32 card and start this step again");
    const services::CardLook look = services::lookAtCard(b_.card());
    constexpr uint32_t kSectors = 64;
    auto* p = static_cast<uint8_t*>(b_.allocate(kSectors * platform::kSector));
    const int64_t begun = now();
    bool ok = p != nullptr;
    for (uint32_t i = 0; ok && i < 32; i++) ok = b_.card().read(i * kSectors, p, kSectors);
    const int64_t speed = 1024 * 1000 / std::max<int64_t>(1, now() - begun);
    b_.card().close();
    card_ = !look.fat32 ? "none" : look.entries ? "files" : "empty";
    ok = ok && look.readable && look.fat32 && speed >= 300;   // recording needs 32 KB/s, with pauses to catch up
    result("card", ok, std::string(info.type) + " " + std::to_string(info.bytes / 1000000) + " MB, " + (!look.readable ? "cannot be read" : !look.fat32 ? "not FAT32" : look.entries ? "holds files" : "empty") + ", " + std::to_string(speed) + " KB/s, nothing written");
  }
  void light() {
    b_.light().set(true);
    ask("light", "Light", "Is the small recording light on?", "seen");
    b_.light().set(false);
  }
  void microphone() {
    b_.log("[Ask] Press the upper button, then speak for 3 seconds.");
    page("Microphone", "Press the upper button, then speak for 3 seconds.", "Start", "");
    press();
    sound_ = static_cast<int16_t*>(b_.allocate(3 * kRate * sizeof(int16_t)));
    if (!sound_) return result("microphone", false, "no memory");
    if (!b_.audio().openInput()) return result("microphone", false, "does not start");
    while (heard_ < 3 * kRate) {
      const size_t n = b_.audio().read(sound_ + heard_, std::min<size_t>(1024, 3 * kRate - heard_));
      if (!n) break;
      heard_ += n;
    }
    const uint32_t lost = b_.audio().lost();
    b_.audio().closeInput();
    // The first quarter second holds the settling of the converter.
    double sum = 0, squares = 0;
    size_t count = 0, clipped = 0;
    for (size_t i = kRate / 4; i < heard_; i++, count++) sum += sound_[i], squares += double(sound_[i]) * sound_[i], clipped += std::abs(int(sound_[i])) > 32600;
    const double mean = count ? sum / double(count) : 0, loud = count ? std::sqrt(std::max(0.0, squares / double(count) - mean * mean)) : 0;
    const bool ok = heard_ == 3 * kRate && !lost && loud >= 20 && clipped < count / 100;
    result("microphone", ok, "level " + std::to_string(int(loud)) + ", " + std::to_string(lost) + " samples lost" +
           (heard_ < 3 * kRate ? ", stopped early" : loud < 20 ? ", as good as silent" : clipped >= count / 100 ? ", far too loud" : ""));
  }
  void speaker() {
    if (!b_.audio().openOutput(kRate)) return result("speaker", false, "does not start");
    int16_t part[256];
    for (int i = 0; i < kRate; i += 256) {           // one second of 660 Hz, fading in and out
      for (int j = 0; j < 256; j++) part[j] = int16_t(6000 * std::sin(6.2831853 * 660 * (i + j) / kRate) * std::min(1.0, std::min(i + j, kRate + 256 - i - j) / 1600.0));
      b_.audio().write(part, 256);
    }
    b_.audio().write(sound_, heard_);
    b_.audio().drain(), b_.audio().closeOutput();
    ask("speaker", "Speaker", "Did you hear a clean tone, and then your own voice at the right speed?", "heard");
  }
  void wifi() {
    page("Wi-Fi and Bluetooth", "One moment.", "", "");
    const size_t n = b_.wifi().scan().size();        // names are not logged
    b_.wifi().leave();
    result("wifi", n > 0, n ? std::to_string(n) + " networks in reach" : "no network found, or the radio does not start");
  }
  void bluetooth() {
    static NoEvents events;
    b_.bluetooth().allowPairing(false);
    const bool ok = b_.bluetooth().start("Self-test", events);
    b_.tasks().sleep(2000);
    if (ok) b_.bluetooth().stop();
    result("bluetooth", ok, ok ? "the radio announces itself" : "does not start");
  }

  platform::Board& b_;
  gfx::Canvas canvas_, turned_;
  std::atomic<int64_t> time_{0};
  int passes_ = 0, fails_ = 0;
  std::string failed_, card_ = "none";
  int16_t* sound_ = nullptr;
  size_t heard_ = 0;
};

}  // namespace

void run(platform::Board& board, app::Console* console) {
  auto test = std::make_shared<Test>(board, console);
  board.keep(test);                                // the console's task uses it too
  test->all();
}

}  // namespace selftest
