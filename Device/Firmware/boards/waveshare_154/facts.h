// Every pin, address, level and time of the reference board, in one place.
// "F 5.1" means section 5.1 of docs/HARDWARE-FACTS.md, which names the primary sources.
#pragma once
#include <cstdint>

#include "boards/waveshare_154/hold.h"

namespace w154 {

namespace pin {                                   // F 4
constexpr int kBoot = 0, kLed = 3;                // the battery is on 4: ADC1, channel 3
constexpr int kPanelRail = 6;                     // low = on
constexpr int kPanelBusy = 8, kPanelReset = 9, kPanelData = 10, kPanelSelect = 11, kPanelClock = 12, kPanelOut = 13;
constexpr int kSoundMaster = 14, kSoundBit = 15, kSoundIn = 16, kSoundWord = 38, kSoundOut = 45;
// 17 holds the battery, high = on: W154_BATTERY_HOLD_PIN in hold.h, which the bootloader needs as well.
constexpr int kPower = 18;                        // the lower button
constexpr int kCardClock = 39, kCardData = 40, kCardCommand = 41;
constexpr int kSoundRail = 42;                    // low = on
constexpr int kAmplifier = 46;                    // high = on
constexpr int kSda = 47, kScl = 48;
}  // namespace pin

// Rails, F 5.3 and 19.1
constexpr int kPanelRailMs = 10;                  // SSD1681 figure 8-1
constexpr int kSoundRailMs = 20;                  // before the first I2C access; 5 ms seen to be enough for the bus

// I2C, F 7
constexpr uint8_t kCodecAddress = 0x18, kClockAddress = 0x51;
constexpr int kI2cHz = 300000;
constexpr int kI2cLimitMs = 20;                   // our limit: the longest transfer takes under 1 ms

// Panel, F 8
constexpr int kPanelHz = 10000000;                // data sheet maximum 20 MHz
constexpr int kPanelResetMs = 10;                 // low, then the same again high
constexpr int kPanelResetBusyMs = 100;
constexpr int kPanelLimitMs = 5000;               // REQ-EPD-6
constexpr int kPanelRiseMs = 50;                  // our limit: BUSY rises about 1 ms after the refresh command

// Sound, F 9
constexpr int kCaptureRate = 16000;
constexpr int kMasterPerSample = 256;
constexpr int kAmplifierWakeMs = 200;             // measured on a board, F 9.4
constexpr int kAmplifierOffMs = 100;              // at least 80 (F 9.4)

// Card, F 10
constexpr int kCardKhz = 20000;                   // 40 MHz only after a test with several cards
constexpr int kCardTries = 3;                     // our limit

// Battery, F 13
constexpr int kDivider = 2;                       // 200k / 200k
constexpr int kLowestMv = 2800, kHighestMv = 4500;  // outside: no battery, or no reading

// Sleep, F 6 and 19.2
constexpr int kReleaseMs = 50;

}  // namespace w154
