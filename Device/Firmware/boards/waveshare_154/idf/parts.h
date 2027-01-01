// The parts of the board as the rest of idf/ sees them. Each lives in the file of the same name, as one static object.
#pragma once
#include <functional>

#include "boards/waveshare_154/bus.h"
#include "platform/platform.h"

namespace w154 {

Bus& bus();
bool beginBuses();                          // after powerUp()
bool codecClock(int sampleRate);            // audio.cpp; what Bus::soundClock does

platform::Clock& clock();
bool beginClock();                          // false: the clock chip does not answer

platform::Tasks& tasks();
void beginTasks();
// Runs `work` on a stack in internal memory and waits. Writing flash and entering deep sleep must not happen on a
// stack in external memory, and callers may have one.
void onInternalStack(const std::function<void()>& work);

platform::Panel& panel();
bool beginPanel();

platform::Buttons& buttons();
void beginButtons();
platform::Light& light();

platform::Audio& audio();
bool beginAudio();                          // false: the codec does not answer
void endAudio();

platform::Card& card();
bool diskModeRequested();
[[noreturn]] void restartInDiskMode(bool german, uint8_t turn);
void runRequestedDiskMode(platform::Board& board);
platform::Store& store();
bool beginStore();

platform::Power& power();
bool beginPower();                          // false: no battery reading
// First thing in the application: reads why it started. True: only the minimal state may run.
bool beginStart();
[[noreturn]] void minimalState();
const std::string& startReport();                 // empty in a release image
std::string stackReport();                        // development image

platform::Wifi& wifi();
platform::Net& net();
platform::Bluetooth& bluetooth();

bool beginUsb(size_t room);                       // cable.cpp: from now on print() goes through the USB driver
[[noreturn]] void serveUsb(const std::function<std::string(std::string_view)>& answer);   // each line, on the caller's task

void log(std::string_view line);
void print(std::string_view text);                // whole, whatever other tasks print
extern void (*g_output)(const std::string&);      // where print() goes; null: standard output

}  // namespace w154
