// Everything the application may ask of a board. A new board implements these and nothing else changes.
// Rules: no call blocks unless its comment says so, and then the limit is stated.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/gfx/canvas.h"
#include "core/input/gestures.h"

namespace platform {

// ---- Time and tasks -------------------------------------------------------
class Clock {
 public:
  virtual ~Clock() = default;
  virtual int64_t ms() = 0;                       // since start, never goes back
  virtual bool utc(int64_t& seconds) = 0;         // false while the clock was never set
  virtual void setUtc(int64_t seconds) = 0;       // also sets the battery-backed clock
};

enum class Priority : uint8_t { Low, Normal, High, Audio };

// A binary signal. wait() returns true if signalled, false after the time limit.
class Signal {
 public:
  virtual ~Signal() = default;
  virtual void set() = 0;
  virtual bool wait(int64_t ms) = 0;
};
class Mutex {
 public:
  virtual ~Mutex() = default;
  virtual void lock() = 0;
  virtual void unlock() = 0;
};
class Lock {
 public:
  explicit Lock(Mutex& m) : m_(m) { m_.lock(); }
  ~Lock() { m_.unlock(); }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;
 private:
  Mutex& m_;
};
class Tasks {
 public:
  virtual ~Tasks() = default;
  // Tasks live until power-off. All are started at start-up, never during a recording.
  virtual void start(const char* name, Priority p, size_t stackBytes, std::function<void()> body) = 0;
  virtual std::unique_ptr<Signal> signal() = 0;
  virtual std::unique_ptr<Mutex> mutex() = 0;
  virtual void sleep(int64_t ms) = 0;
};

// ---- Screen, buttons, light ----------------------------------------------
enum class Refresh : uint8_t { Partial, Full };
class Panel {
 public:
  virtual ~Panel() = default;
  // Blocks until the picture is on the glass, at most 5 s. False if the panel does not answer;
  // after that every call returns false at once until the next start.
  virtual bool show(const gfx::Canvas& turned, Refresh kind) = 0;
  virtual void sleep() = 0;
};
struct ButtonEdge {
  bool lower;       // the physical button: lower is also the power button
  bool down;
  int64_t ms;
};
class Buttons {
 public:
  virtual ~Buttons() = default;
  // Edges are time-stamped when they happen. A button that is already down at the start gives one edge with time 0:
  // the press that woke the device.
  virtual bool poll(ButtonEdge& out) = 0;
  virtual void onEdge(std::function<void()> wake) = 0;
};
class Light {
 public:
  virtual ~Light() = default;
  virtual void set(bool on) = 0;
};

// ---- Audio ----------------------------------------------------------------
class Audio {
 public:
  virtual ~Audio() = default;
  // Returns when sound can be heard whole (about 200 ms after a quiet spell).
  virtual bool openOutput(int sampleRate) = 0;
  virtual size_t write(const int16_t* samples, size_t count) = 0;  // blocks while its buffer is full
  virtual void drain() = 0;                                        // blocks until everything was heard
  virtual void closeOutput() = 0;
  // Capture at 16 kHz, 16 bit, mono. Samples are kept from this call on.
  virtual bool openInput() = 0;
  virtual size_t read(int16_t* samples, size_t count) = 0;         // blocks up to 100 ms; 0 is an error
  virtual uint32_t lost() = 0;                                     // samples dropped since openInput
  virtual void closeInput() = 0;
};

// ---- Storage --------------------------------------------------------------
constexpr size_t kSector = 512;
struct CardInfo {
  uint64_t bytes = 0;
  bool readOnly = false;
  char type[12] = "";     // as shown on the Storage page, such as SDHC/XC
};
// The card below the file system. Each sector is one possible point of a power cut.
class Card {
 public:
  virtual ~Card() = default;
  virtual bool open(CardInfo& info) = 0;          // also after a card was changed
  virtual void close() = 0;
  virtual bool read(uint32_t sector, uint8_t* data, uint32_t count) = 0;
  virtual bool write(uint32_t sector, const uint8_t* data, uint32_t count) = 0;
  virtual bool flush() = 0;
};
// Small values that survive a restart: settings, networks, key, pairings.
class Store {
 public:
  virtual ~Store() = default;
  virtual bool get(const char* key, std::string& value) = 0;
  virtual bool set(const char* key, std::string_view value) = 0;  // old or new after a power cut
  virtual bool remove(const char* key) = 0;                       // the bytes are gone when it returns true
  virtual bool eraseAll() = 0;
};

// ---- Power ----------------------------------------------------------------
enum class Wake : uint8_t { PowerOn, Button, Timer, Restart, Crash };
struct PowerState {
  int millivolts = 0;     // under the present load
  bool computer = false;  // attached to a computer over USB
};
class Power {
 public:
  virtual ~Power() = default;
  virtual Wake wake() = 0;
  virtual PowerState read() = 0;
  // Does not return. The next start sees Wake::Button or Wake::Timer. 0 means no timer.
  [[noreturn]] virtual void sleep(int64_t seconds) = 0;
  [[noreturn]] virtual void restart() = 0;
  virtual std::string missing() = 0;              // a required capability the board lacks, or empty
};
struct MemoryState { uint32_t values[7]; };       // internal free, largest, lowest; DMA the same; PSRAM free

// ---- Network --------------------------------------------------------------
struct Network { std::string name; int rssi = 0; bool open = false; };
enum class Join : uint8_t { Ok, NotFound, Refused, NoAnswer, Error, Cancelled };
struct Link { bool up = false; std::string name, address; int rssi = 0; };
class Wifi {
 public:
  virtual ~Wifi() = default;
  virtual std::vector<Network> scan() = 0;        // blocks up to 5 s; strongest first, names once
  virtual Join join(const std::string& name, const std::string& password) = 0;  // blocks up to 14 s
  // Ends join() from another task. It also counts just before join(): only expect() forgets it, so call that under
  // the lock that guards the decision to cancel.
  virtual void cancel() = 0;
  virtual void expect() = 0;
  virtual void leave() = 0;                       // turns the radio off
  virtual Link link() = 0;
  virtual bool networkTime(int64_t& utc) = 0;     // blocks up to 10 s
};

// A byte stream. Every wait has a limit; -1 is an error, 0 is a clean end.
class Stream {
 public:
  virtual ~Stream() = default;
  virtual int read(void* data, size_t size, int64_t limitMs) = 0;
  virtual bool write(const void* data, size_t size, int64_t limitMs) = 0;
  virtual void close() = 0;                       // may be called from another task to end a wait
};
class Listener {
 public:
  virtual ~Listener() = default;
  virtual std::unique_ptr<Stream> accept(int64_t limitMs) = 0;
  virtual void close() = 0;
};
class Net {
 public:
  virtual ~Net() = default;
  // Encrypted connections check the server's certificate.
  virtual std::unique_ptr<Stream> connect(const std::string& host, int port, bool encrypted, int64_t limitMs) = 0;
  virtual std::unique_ptr<Listener> listen(int port) = 0;
  virtual bool announce(const std::string& instance, int port) = 0;  // Bonjour _ideas._tcp
  virtual void hush() = 0;
};

// ---- Bluetooth ------------------------------------------------------------
enum class Characteristic : uint8_t { SendNetwork, SetupStatus, NearbyNetworks, Commands, Replies, Extension };
class BluetoothEvents {
 public:
  virtual ~BluetoothEvents() = default;
  // Called on the Bluetooth task: must only copy and signal.
  virtual void connected(int peer) = 0;
  virtual void disconnected(int peer) = 0;
  virtual void paired(int peer, bool ok) = 0;     // also after an old pairing was recognized
  virtual void written(int peer, Characteristic c, std::string_view value) = 0;
  virtual std::string valueOf(int peer, Characteristic c) = 0;
};
// The board enforces: SetupStatus is readable by anyone; everything else needs a paired, encrypted link;
// larger packets and the faster radio mode are asked for only after pairing.
class Bluetooth {
 public:
  virtual ~Bluetooth() = default;
  virtual bool start(const std::string& name, BluetoothEvents& events) = 0;
  virtual void stop() = 0;
  virtual void allowPairing(bool allowed) = 0;    // otherwise new pairings are refused and not counted
  // False if there is no room yet (try again) or the peer is gone (see connected()).
  virtual bool notify(int peer, Characteristic c, std::string_view value) = 0;
  virtual bool linked(int peer) = 0;
  // A slow rhythm for all connections. Wi-Fi shares the antenna, and the radio needs it without long gaps.
  virtual void calm(bool on) = 0;
  virtual int payload(int peer) = 0;              // largest notification, at most 512
  virtual bool forgetAll() = 0;
};

// ---- The board ------------------------------------------------------------
class Board {
 public:
  virtual ~Board() = default;
  virtual Clock& clock() = 0;
  virtual Tasks& tasks() = 0;
  virtual Panel& panel() = 0;
  virtual Buttons& buttons() = 0;
  virtual Light& light() = 0;
  virtual Audio& audio() = 0;
  virtual Card& card() = 0;
  virtual bool supportsDiskMode() const { return false; }
  // turn: gfx::Turn of the interface; 2 (Down) is how a new Recorder is held.
  virtual void restartInDiskMode(bool /*german*/ = false, uint8_t /*turn*/ = 2) {}
  virtual Store& store() = 0;
  virtual Power& power() = 0;
  virtual Wifi& wifi() = 0;
  virtual Net& net() = 0;
  virtual Bluetooth& bluetooth() = 0;
  virtual MemoryState memory() = 0;
  virtual uint32_t random() = 0;
  virtual void* allocate(size_t bytes) = 0;       // large buffers, external memory; null if there is none left
  // Holds something until every task has ended. A device never ends its tasks; the simulator does, at power-off.
  virtual void keep(std::shared_ptr<void>) {}
  virtual void log(std::string_view line) = 0;    // never note text, names, addresses or secrets
};

}  // namespace platform
