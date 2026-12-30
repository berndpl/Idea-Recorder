// Decisions around starting and sleeping: crash loops, why the device woke, and the longest sleep.
#pragma once
#include <cstdint>

#include "platform/platform.h"

namespace w154 {

// ---- Crash loop (R-DEV-2) ---------------------------------------------------
// Kept in memory that survives restarts but not a loss of power, where it holds random values: hence the check word.
struct CrashMemory { uint32_t crashes, check; };
constexpr uint32_t kCrashLimit = 3;
constexpr int64_t kGoodStartMs = 60000;       // a crash later than this is not a crash at the start

// True: start the minimal state instead of the application.
bool minimalStart(CrashMemory& m, bool crashed);
void goodStart(CrashMemory& m);               // after kGoodStartMs, or when sleep was reached

// ---- Wake cause -------------------------------------------------------------
enum class Reset : uint8_t { PowerOn, DeepSleep, Software, Crash };
platform::Wake wakeCause(Reset reset, bool button);

// ---- Sleep timer ------------------------------------------------------------
// A development image must be back within 2 minutes, because USB is gone in deep sleep (R-DEV-1). The application
// already asks for short sleeps then; this holds even if it does not. 0 means no timer.
constexpr int64_t kDevSleepSeconds = 100;     // the start itself takes the rest
constexpr int64_t kDevAwakeMs = 20000;        // for commands after every start
int64_t sleepSeconds(int64_t wanted, bool development);
// How long a sleep that is asked for at `nowMs` after the start must still be put off.
int64_t awakeMs(int64_t nowMs, bool development);

}  // namespace w154
