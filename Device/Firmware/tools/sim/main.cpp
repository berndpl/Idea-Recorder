// The Recorder on the Mac: the same application, a simulated board.
//
//   recorder_sim                         a window with two buttons, real time
//   recorder_sim --script file|-         commands from a file or the terminal, simulated time (fast)
//   recorder_sim --real --script -       the same, in real time and with a pseudo terminal for tools/bench-sim.sh
//
// Options: --notes N (invented notes, 12), --setup default|owner, --german, --card file (kept between runs),
// --state file (settings, kept), --shots folder, --http port, --ble (prints the simulated radio's port), --online port (stand-in provider),
// --selftest (the image of docs/DEPLOY.md step 3; --answer: presses what it asks for; --break part: that part fails),
// --no-window. Everything listens on 127.0.0.1 only, and nothing is announced on the network.
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>

#include "tools/sim/script.h"
#include "tools/sim/window.h"

namespace {

// A terminal device that behaves like the Recorder's USB port: lines in, lines and log out.
struct Pty {
  int fd = -1, far = -1;
  std::string path, in;
  std::mutex m;
  bool open() {
    char name[128];
    termios raw{};
    cfmakeraw(&raw);
    // Many simulators starting at once are now and then refused; a moment later there is one.
    for (int i = 0; ::openpty(&fd, &far, name, &raw, nullptr); i++) {
      if (i == 50) return std::cerr << "no pseudo terminal: " << std::strerror(errno) << "\n", false;
      ::usleep(100000);
    }
    ::fcntl(fd, F_SETFL, O_NONBLOCK);
    path = name;
    return true;
  }
  void write(std::string_view line) {
    std::lock_guard hold(m);
    std::string s(line);
    s += "\r\n";
    for (size_t at = 0; at < s.size();) {
      const ssize_t n = ::write(fd, s.data() + at, s.size() - at);
      if (n > 0) { at += size_t(n); continue; }
      pollfd p{fd, POLLOUT, 0};
      if (::poll(&p, 1, 50) <= 0) return;            // nobody reads: drop it, as USB does
    }
  }
  bool read(std::string& line) {
    char b[256];
    for (ssize_t n; (n = ::read(fd, b, sizeof b)) > 0;) in.append(b, size_t(n));
    const size_t end = in.find('\n');
    if (end == std::string::npos) return false;
    line = in.substr(0, end), in.erase(0, end + 1);
    return true;
  }
};

bool loadState(sim::Device& d, const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::string key;
  size_t size;
  while (f >> key >> size) {
    std::string v(size, 0);
    f.get(), f.read(v.data(), std::streamsize(size));
    d.store_.values[key] = v;
  }
  return f.eof();
}
void saveState(sim::Device& d, const std::string& path) {
  std::ofstream f(path, std::ios::binary);
  for (const auto& [k, v] : d.store_.values) f << k << " " << v.size() << " " << v << "\n";
}

}  // namespace

int main(int argc, char** argv) {
  std::string setup = "default", cardFile, stateFile, shots = ".", scriptFile;
  int notes = 12, http = 0, online = 0;
  std::string broken;
  bool selftest = false, answer = false, german = false, real = false, windowed = true, radio = false;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    const auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--notes") notes = std::atoi(next().c_str());
    else if (a == "--setup") setup = next();
    else if (a == "--selftest") selftest = true;
    else if (a == "--answer") answer = true;
    else if (a == "--break") broken = next();
    else if (a == "--german") german = true;
    else if (a == "--card") cardFile = next();
    else if (a == "--state") stateFile = next();
    else if (a == "--shots") shots = next();
    else if (a == "--script") scriptFile = next(), windowed = false;
    else if (a == "--real") real = true;
    else if (a == "--no-window") windowed = false, real = true;
    else if (a == "--http") http = std::atoi(next().c_str());
    else if (a == "--ble") radio = true;
    else if (a == "--online") online = std::atoi(next().c_str());
    else return std::cerr << "unknown option " << a << "\n" << script::Runner::help() << "\n", 2;
  }
  real = real || windowed;
  const auto settings = [&](model::Settings& s) {
    if (setup == "default") s = model::Settings();      // what a new Recorder starts with
    if (setup == "owner") kit::owner(s);
    if (german) s.language = model::Language::German;
  };
  std::ifstream kept(cardFile);
  const bool old = !cardFile.empty() && kept.good();
  static kit::Kit k(old ? 0 : notes, settings, real);
  if (old && !k.d.card_.image.load(cardFile)) return std::cerr << "cannot read " << cardFile << "\n", 1;
  if (!stateFile.empty()) loadState(k.d, stateFile);
  if (http) k.d.net_.mapListen(80, http);
  if (online) k.d.net_.mapHost("api.openai.com", 443, online);
  if (real) k.d.setUtc(std::time(nullptr) - k.d.nowMs() / 1000);
  script::Runner runner(k, shots);
  k.d.audio_.keep = false, k.d.panel_.keep = false;
  k.selftest = selftest;
  if (selftest) k.d.computer = true, k.d.wifi_.set({{"Harbour", "invented-password"}});
  if (!broken.empty() && !kit::breakPart(k.d, broken)) return std::cerr << "unknown part " << broken << "\n", 2;

  Pty pty;
  std::atomic<bool> ending{false};
  std::thread terminal;
  if (real) {
    if (!pty.open()) return 1;                       // rather than run on where nobody can reach it
    k.d.onLine = [&](std::string_view line) {
      pty.write(line);
      if (answer && line.starts_with("[Ask]")) k.port.asked = line.find("the lower button") == line.npos ? 1 : 0;
    };
    std::cout << "terminal " << pty.path << std::endl;
    terminal = std::thread([&] {                     // passes commands on and answers, like the USB port
      while (!ending) {
        std::string line;
        if (!pty.read(line)) { std::this_thread::sleep_for(std::chrono::milliseconds(3)); continue; }
        if (!k.d.awake() || !k.port.handler) continue;
        std::lock_guard hold(k.port.m);
        k.port.fromTerminal.push_back(line);
      }
    });
    k.port.toTerminal = [&](const std::string& s) { pty.write(s); };
  }

  if (radio) std::cout << "bluetooth " << k.d.bluetooth_.port() << std::endl;
  k.d.powerOn();
  bool good = true;
  if (windowed) {
    std::mutex hands;                                // buttons come from the window, time from the thread below
    std::vector<std::pair<bool, bool>> presses;
    std::thread life([&] {
      while (!ending) {
        std::vector<std::pair<bool, bool>> now;
        { std::lock_guard hold(hands); now.swap(presses); }
        for (auto [lower, down] : now) k.d.button(lower, down, false);
        k.d.run(5);
      }
    });
    window::run({.glass = [&] { std::lock_guard hold(k.d.panel_.m); return k.d.panel_.glass; },
                 .turn = [&] { std::string s; return k.d.store_.get("settings", s) ? int(model::Settings::unpack(s).orientation) : int(model::Settings().orientation); },
                 .light = [&] { return !k.d.lit.empty() && k.d.lit.back().on; },
                 .button = [&](bool lower, bool down) { std::lock_guard hold(hands); presses.push_back({lower, down}); },
                 .closed = [&] { ending = true; }});
    life.join();
  } else {
    std::ifstream file;
    if (!scriptFile.empty() && scriptFile != "-") {
      file.open(scriptFile);
      if (!file) return std::cerr << "cannot read " << scriptFile << "\n", 1;
    }
    std::istream& in = file.is_open() ? file : std::cin;
    int number = 0;
    if (real) {                                      // time goes on while the terminal is silent
      std::atomic<bool> eof{false};
      std::mutex m;
      std::vector<std::string> lines;
      std::thread reader([&] {
        for (std::string line; std::getline(in, line);) { std::lock_guard hold(m); lines.push_back(line); }
        eof = true;
      });
      while (true) {
        std::string line;
        bool have = false;
        { std::lock_guard hold(m); if (!lines.empty()) line = lines.front(), lines.erase(lines.begin()), have = true; }
        if (have) {
          const auto r = runner.obey(line);
          number++, good = good && r.ok;
          if (!r.text.empty() || !line.empty()) std::cout << (r.ok ? "ok " : "FAILED ") << r.text << std::endl;
        } else if (eof) break;
        else if (const int b = k.port.asked.exchange(-1); b >= 0) k.d.run(3000), k.d.press(b == 0);   // reads first: the page takes 2 s
        else k.d.run(20);
      }
      reader.join();
    } else {
      for (std::string line; std::getline(in, line);) {
        const auto r = runner.obey(line);
        number++, good = good && r.ok;
        if (!r.ok) std::cout << (scriptFile.empty() ? "" : scriptFile + ":" + std::to_string(number) + ": ") << line << ": " << r.text << "\n";
        else if (!r.text.empty()) std::cout << r.text << "\n";
      }
    }
  }
  ending = true;
  if (terminal.joinable()) terminal.join();
  k.d.pullPower();
  if (!cardFile.empty()) k.d.card_.image.save(cardFile);
  if (!stateFile.empty()) saveState(k.d, stateFile);
  return good ? 0 : 1;
}
