# Hardware facts

Board: Waveshare ESP32-S3-ePaper-1.54, version V2 (8 MB flash, 8 MB PSRAM), 200 x 200 black/white panel.

Nothing here was measured on a board by the author. It comes from documents, public source code and, where marked, values confirmed in an earlier working firmware. "Derived" means calculated or concluded here, not stated by a source.

**Contents:** 1 Sources, 2 Risk table, 3 Revisions, 4 Pins, 5 Power, 6 Buttons and wake, 7 I2C, 8 E-paper, 9 Codec and amplifier, 10 SD card, 11 Clock chip, 12 Temperature sensor, 13 Battery and charging, 14 LED, 15 USB, 16 Memory, 17 Deep sleep and resets, 18 Brownout, 19 Orders with timings, 20 Contradictions, 21 One-source facts, 22 Traps, 23 Check first on a real board.

## 1. Sources

| Key | Source | Independence and licence |
|---|---|---|
| SCH | Waveshare schematic, 1 sheet, dated 2025-11-28: `04_Hardware/Schematics/ESP32-S3-Touch-ePaper-1.54-Schematic.pdf` in the WS repository. Cited by block title and part number | Primary. Shows V2 (touch variant) |
| WS | https://github.com/waveshareteam/ESP32-S3-ePaper-1.54 at commit `16ab0e8`. Paths below are under `02_Example/ESP-IDF/V2/` | Vendor code. No licence at repository root: facts only |
| DOC | https://docs.waveshare.com/ESP32-S3-ePaper-1.54 and its `/FAQ`, `/ESP-IDF` pages | Vendor text |
| PANEL | https://files.waveshare.com/wiki/common/1.54inch_e-paper_V2_Datasheet.pdf | Panel datasheet |
| SSD | SSD1681 rev 0.13: https://cdn-learn.adafruit.com/assets/assets/000/099/573/original/SSD1681.pdf | Controller datasheet |
| EPD-LIB | https://raw.githubusercontent.com/waveshareteam/e-Paper/master/Arduino/epd1in54_V2/epd1in54_V2.cpp | Vendor, permissive (MIT-style text in file) |
| GX | https://github.com/ZinggJM/GxEPD2 at `de82887`, `src/epd/GxEPD2_154_D67.*` | Independent. GPL-3: facts only, do not copy |
| UNI | https://github.com/Forrest404/unidex at `87719c7`, `src/core/` | Independent firmware for this board. PolyForm Noncommercial: facts only, do not copy |
| ES | ES8311 datasheet rev 10.0: https://files.waveshare.com/wiki/common/ES8311.DS.pdf | Codec datasheet |
| CODEC-DEV | Espressif `esp_codec_dev`, `device/es8311/es8311.c`, as bundled in WS `02_Example/Arduino/08_Audio_Test/src/esp_codec_dev/` | Apache-2.0 |
| BSP | https://github.com/espressif/esp-bsp at `850ee48`, `components/es8311/es8311.c` | Apache-2.0 |
| AMP | https://dl.espressif.com/dl/schematics/NS4150B.pdf | The file is the NS4150 V1.0 sheet (2011), not a "B" sheet |
| RTC | NXP PCF85063A rev 6: https://files.waveshare.com/wiki/common/Pcf85063atl1118-NdPQpTGE-loeW7GbZ7.pdf | Datasheet |
| SHT | https://files.waveshare.com/wiki/common/SHTC3_Datasheet.pdf | Datasheet |
| S3 | ESP32-S3 datasheet v2.2: https://documentation.espressif.com/esp32-s3_datasheet_en.pdf | Primary |
| PICO | ESP32-S3-PICO-1 datasheet v1.2: https://documentation.espressif.com/esp32-s3-pico-1_datasheet_en.pdf | Primary |
| TRM | ESP32-S3 technical reference manual v1.8: https://documentation.espressif.com/esp32-s3_technical_reference_manual_en.pdf | Primary |
| IDF | https://github.com/espressif/esp-idf/tree/v6.1.1 (paths given per fact) | Apache-2.0 |
| XZ | https://github.com/78/xiaozhi-esp32 at `caf76ef`, `main/boards/waveshare/esp32-s3-epaper-1.54/` | Built on the vendor's code: **counts as WS**, except for its V1 build settings |
| FW | "existing firmware: file:lines". Bare values only | Derived from WS for pins and panel tables, so it confirms that values work, not that they are independent |
| HA | https://community.home-assistant.io/t/waveshare-esp32-s3-touch-epaper-1-54-working-esphome-voice-assistant-config-analog-es8311-mic-gotcha-i2s-bus-deadlock/1023975 (read 2026-12-24) | Independent report by an owner of this board, V2, with ESPHome |
| AMP-B | https://micros.com.pl/mediaserver/ULNS4150b_NSIWAY_0001.pdf, NS4150B V1.1 (2022) | Sheet of the right part. Values read by the last reviewer: start-up 120 ms typical, shutdown 80 ms minimum |

**Confidence.** High: at least two independent sources, or a primary datasheet for a property of the part itself. Medium: one good source, or a conclusion from good sources. Low: one weak source or an estimate.

## 2. Risk table: facts that can stop the first start or do damage

| Fact | Value | Source A | Source B | State |
|---|---|---|---|---|
| Battery hold | GPIO17, high = on | SCH "VBAT": R64, T2, Q4 | WS `07_BATT_PWR_Test`, `12_RTC_Sleep_Test`; UNI `power.cpp`; FW recorder/recorder.ino:1185-1193 | Two sources |
| E-paper rail | GPIO6, low = on | SCH: Q2, R71 | WS power component; UNI `display.cpp` | Two sources |
| Audio rail | GPIO42, low = on | SCH "Codec": Q6, R73 | WS power component; UNI `audio.cpp` | Two sources |
| Rail needed for I2C | GPIO42 must be low before any I2C access | UNI `clock.cpp` (observed) | HA (observed: after a cold start with the rail off no device answers, SCL held low); WS examples and FW turn it on first | Two sources. The cause is open |
| E-paper pins | BUSY 8, RST 9, D/C 10, CS 11, SCLK 12, SDI 13 | SCH "e-Paper&Touch" | UNI `display.cpp`; WS | Two sources |
| BUSY | High = busy | PANEL note 1.5-4 | GX, UNI, WS | Two sources |
| Refresh commands | See section 8 | SSD command table | EPD-LIB, GX, UNI | Two sources |
| Custom waveform bytes | See section 8.5 | EPD-LIB | None independent (UNI quotes the vendor) | **One source.** Use the built-in waveform and this does not matter |
| Codec address | 0x18 | SCH "Codec": CE to ground, R57 | ES, I2C section; UNI `audio.cpp` | Two sources |
| Codec clock | MCLK on GPIO14, 256 x sample rate | SCH; CODEC-DEV table | UNI `audio.cpp` | Two sources |
| Amplifier enable | GPIO46, high = on | SCH "PA&SPEAKER&MIC": R67, R69; AMP table 2 | WS board config; UNI | Two sources |
| Card pins | CLK 39, CMD 41, D0 40, 1-bit | SCH "SD_Card" | WS `04_SD_Card`; UNI `storage.cpp` | Two sources |
| Card power | Always on, no switch | SCH "SD_Card": pin 4 to 3V3 | UNI `power.cpp` comment | Two sources |
| Buttons | BOOT GPIO0, PWR GPIO18, low = pressed, 10k pull-ups | SCH "OUTPUT&KEY" R1, "VBAT" R58 | UNI `power.cpp`; WS | Two sources |
| Wake pins | GPIO0 to 21 only | S3 section 2 (RTC pins) | TRM 6.9; UNI and WS wake on 0 and 18 | Two sources |
| Start-mode pins | GPIO0 (low = download), 46 (stay low), 45 (stay low), 3 | PICO 2.3; S3 section 3 (one maker) | DOC FAQ: hold BOOT at power-on for download mode. SCH: BOOT button and R1 on GPIO0, R69 on GPIO46 | Two for 0 and 46. **One maker only for 45 and 3** |
| Panel reset | Active low; low 10 ms, high 10 ms, then 0x12 | PANEL note 1.5-3 and 4.2 | UNI `display.cpp` (same times); GX | Two sources |
| Panel power-off | 0x22 83, 0x20, wait, then 0x10 01, no BUSY wait, rail last | SSD figure 8-1, commands 10h and 22h | GX, UNI | Two sources |
| USB pins | D- 19, D+ 20 | SCH "USB" | S3 pin table | Two sources |
| Flash | 8 MB, quad, 3.3 V | PICO table 1-1 | DOC; XZ `config.json` (V2) | Two sources |
| PSRAM | 8 MB, **octal**, 3.3 V, up to 80 MHz | PICO table 1-1 | WS `sdkconfig.defaults` | Two sources |
| Battery divider | GPIO4, 200k/200k, factor 2 | SCH: R21, R38 | WS `01_ADC_Test`; UNI `battery.cpp` | Two sources |
| Battery calibration | Reads about 2 % low | UNI `battery.cpp`, one board | S3 ADC table: +/-100 mV at the cell (2.4 %) is normal | Fits; differs from board to board. Measure |
| Clock address | 0x51 | RTC section 9 | WS `02_I2C_PCF85063`; UNI | Two sources |
| Pins held in sleep | GPIO17 is mandatory | SCH: R66 pulls the base low | WS `12_RTC_Sleep_Test`; UNI; FW recorder/src/app/sleep.cpp:111-116 | Two sources |
| Charge pins | No GPIO sees charge state or USB voltage | SCH: STAT goes to the red LED only | UNI `power.cpp` comment (USB voltage) | Two for USB voltage, **one for STAT** |

## 3. Board revisions

| | V1 | V2 (this project) |
|---|---|---|
| Chip | ESP32-S3FH4R2 | ESP32-S3-PICO-1-N8R8 |
| Flash / PSRAM | 4 MB / 2 MB | 8 MB / 8 MB |
| PSRAM bus | Quad | Octal |
| Pin map | Same | Same |

- V2 was phased in from 1 November 2025. V2 boards carry "V2" on the back or on the board print; no mark means V1. Source: DOC overview and FAQ. Confidence: medium (vendor only).
- Images are not interchangeable: with the wrong PSRAM mode the memory does not start. Sources: DOC FAQ (not interchangeable); WS `sdkconfig.defaults` of V2 selects octal; XZ `config.json` builds V1 with quad and 4 MB, V2 with 8 MB. Confidence: high.
- Same pins on both: the V1 and V2 example pin files in WS are identical. XZ uses one pin file for both. Confidence: medium. No V1 schematic is published.
- **Recognise in software:** read flash size and PSRAM size at start. 8/8 is V2, 4/2 is V1. FW recorder/recorder.ino:4506-4517 refuses to run below 8 MB PSRAM. Confidence: high.
- Variants with and without touch exist. The touch controller (FT6336, address 0x38) is only on the touch variant. Source: DOC; WS `13_FT6336_Test`. An absent answer at 0x38 is normal.

## 4. Pins

Directions are seen from the ESP32-S3. All pins are 3.3 V. Unless noted: SCH pin table plus WS pin files, confidence high.

| GPIO | Function | Dir | Active | Notes |
|---|---|---|---|---|
| 0 | BOOT button | in | low | Start-mode pin. External 10k pull-up (R1) |
| 1, 2 | Free, on header | | | |
| 3 | Green LED | out | low | Start-mode pin (JTAG source). LED and 24k (R3) to 3V3. Also on header |
| 4 | Battery voltage | analog in | | ADC1 channel 3 |
| 5 | Clock-chip interrupt | in | low | Open drain. SCH shows **no** pull-up: use the internal one |
| 6 | E-paper rail | out | **low = on** | 10k pull-up (R71): off by default |
| 7 | Touch reset | out | low | Touch variant only |
| 8 | E-paper BUSY | in | high = busy | |
| 9 | E-paper reset | out | low | |
| 10 | E-paper D/C | out | high = data | |
| 11 | E-paper CS | out | low | |
| 12 | E-paper SCLK | out | | |
| 13 | E-paper SDI | out | | No data line back from the panel |
| 14 | I2S MCLK | out | | |
| 15 | I2S BCLK | out | | |
| 16 | I2S data, codec to ESP | in | | Codec pin ASDOUT |
| 17 | Battery hold | out | **high = on** | Base resistor 10k to ground (R66): off by default |
| 18 | PWR button | in | low | External 10k pull-up (R58) |
| 19, 20 | USB D-, D+ | | | 22 ohm in series. Also on header |
| 21 | Touch interrupt | in | low | Touch variant only |
| 33 to 37 | Internal octal PSRAM | | | **Never use** (PICO pin table, note) |
| 38 | I2S LRCK | out | | |
| 39 | SD CLK | out | | 10k pull-up |
| 40 | SD D0 | both | | 10k pull-up. SCH name: SD_MISO |
| 41 | SD CMD | both | | 10k pull-up. SCH name: SD_MOSI |
| 42 | Audio rail | out | **low = on** | 10k pull-up (R73): off by default. SCH name: PA_EN |
| 43, 44 | UART0 TX, RX | | | On header. 499 ohm in TX |
| 45 | I2S data, ESP to codec | out | | Start-mode pin: high at chip reset selects 1.8 V flash supply |
| 46 | Amplifier enable | out | high = on | Start-mode pin. 10k pull-down (R69). SCH name: PA_CTRL |
| 47 | I2C SDA | both | | 4.7k pull-up. Also on header |
| 48 | I2C SCL | out | | 4.7k pull-up. Also on header |

**Start-mode pins** (PICO 2.3, S3 section 3; high):

- GPIO0 low and GPIO46 low at chip reset: download mode. GPIO0 low and GPIO46 high: forbidden combination. The board's R69 keeps GPIO46 low.
- GPIO45 must be low at chip reset. The internal pull-down does this; nothing on the board pulls it up.
- GPIO3 has no internal pull and only matters if an eFuse is set. The LED path pulls it up weakly. Leave the eFuse alone.
- Levels are sampled at **chip reset**, with a hold time of at least 3 ms (S3 section 3). Deep-sleep wake and software restart are core resets (TRM table 7.1-1), so they do not sample them again. The PICO sheet says "system reset" instead of "chip reset": see section 20.

**Power-up pulses.** GPIO1 to 14 and GPIO17 show a low pulse of about 60 us at power-up (S3 table 2-2; high). For GPIO6 this could switch the panel rail on briefly, before the pull-up wins; harmless. GPIO42, 45 and 46 are not in that table.

**Header J1** (SCH; medium): 1 GPIO1, 2 VSYS, 3 GPIO2, 4 3V3, 5 GPIO3, 6 GND, 7 USB D-, 8 GPIO48, 9 USB D+, 10 GPIO47, 11 GPIO43, 12 GPIO44.

## 5. Power

### 5.1 Supply path (SCH "VBAT", "&ADC"; high for the circuit)

```
USB 5 V --- diode D4 ------------------+
                                       +--- VSYS --- buck MP1605 --- 3V3 (3.31 V, 2 A max)
battery --- Q4 (hold) --- Q5 (no USB) -+
```

- Q4 connects the battery. Its gate is pulled to the battery by 100k (R63), so it is **off** unless something pulls it low.
- Two things pull it low: GPIO17 high (through transistor T2), or the PWR button while pressed (through diode D9).
- Q5 disconnects the battery path while USB voltage is present.
- 3V3 is therefore on when USB is present, **or** PWR is pressed, **or** GPIO17 is high.

What follows:

1. On battery the board runs only while PWR is pressed until firmware drives GPIO17 high. **Everything before that point lengthens the press the user must hold.** DOC tells users to hold PWR until the sample shows it is on. Drive GPIO17 first, before logging, memory tests and panel work.
2. GPIO17 low on battery is a true power-off. On USB it does nothing.
3. Drive GPIO17 high on USB as well, or the board dies when the cable is pulled.
4. A gap in GPIO17 switches the board off. The gate discharges through 100k, so only a gap well below roughly 100 us is likely to survive. Derived estimate, low confidence: design for **no** gap.
5. To power off with PWR still pressed, wait for release: the button alone keeps the board alive.
6. Write the output **level** first, then make the pin an output. The reverse order gives a low pulse. Derived from IDF `components/esp_driver_gpio/include/driver/gpio.h`; high.

### 5.2 Rails

| Rail | Feeds | Switch | Default |
|---|---|---|---|
| 3V3 | ESP32, SD card, temperature sensor, I2C pull-ups, clock chip through a diode | none | on with the board |
| EPD3V3 | Panel controller supply and logic supply, panel boost circuit | GPIO6 low (Q2) | off |
| PAVCC / A3V3 | Codec analog, digital and pin supply, microphone, amplifier | GPIO42 low (Q6) | off |
| Clock-chip supply | Clock chip | 3V3 or battery through diodes D1, D2 | on while a battery is present |

Source: SCH; confidence high. The SD card cannot be power-cycled by firmware while USB is present.

### 5.3 Order and settle times

- On: GPIO17, then the panel rail, then the audio rail. Source: WS `12_RTC_Sleep_Test/components/user_app/user_app.cpp`; FW recorder/recorder.ino:1185-1193. No source says the order of the two rails matters.
- Panel rail to first reset: at least 10 ms (SSD figure 8-1; high). UNI uses 10 ms, FW 200 ms for both rails (recorder/recorder.ino:1185-1193).
- Audio rail to first I2C access: UNI waits 5 ms for the bus and 20 ms for the codec. FW waits 200 ms after the rails and 50 ms more before the codec (FW recorder/recorder.ino:4519-4522). No datasheet value. Suggested: 20 ms, then retry the first write.

### 5.4 Do not feed an unpowered part through its pins

- Panel inputs must stay below supply + 0.5 V (SSD section 9). Codec digital inputs must stay below pin supply + 0.3 V (ES, absolute maximum). High confidence.
- So before a rail goes off, its signal pins must be low or high-impedance: GPIO9 to 13 for the panel; GPIO14, 15, 38, 45 for the codec. UNI makes the I2S pins inputs before its codec is unpowered.
- The two I2C lines still feed the unpowered codec through 4.7k each. That cannot be avoided on this board. If the codec clamps the bus, up to about 0.6 mA per line flows in sleep (derived, low). DOC FAQ quotes about 1 mA sleep current for the board, which this could explain. Open question.

## 6. Buttons and wake

| | BOOT (GPIO0) | PWR (GPIO18) |
|---|---|---|
| Level | low = pressed | low = pressed |
| Pull-up | 10k to 3V3 (R1) | 10k to 3V3 (R58) |
| Extra effect | Held at power-on: download mode | Powers the board while pressed |
| Can wake from deep sleep | yes | yes |

- Source: SCH "OUTPUT&KEY" and "VBAT"; UNI `power.cpp`; confidence high. No internal pull-ups are needed.
- PWR is read through a Schottky diode (D8), so "pressed" is a few hundred millivolts, not zero. Still a valid low. Derived, medium.
- Wake: `ext1`, "any low". It works with the RTC peripherals off. All ext1 pins on the S3 share one level (IDF `docs/en/api-reference/system/sleep_modes.rst`, External Wakeup; high). `ext0` takes one pin and needs the RTC peripherals powered.
- The wake condition is a level. Going to sleep with a button pressed wakes the board at once: check for release first, wait 50 ms, check again (FW recorder/src/app/sleep.cpp:67-69; UNI has the same rule).
- Both buttons can wake. WS uses 0, 5 and 18; UNI 0 and 18; FW only 18, to keep a single wake gesture. Because deep-sleep wake is a core reset, GPIO0 low at wake should not enter download mode. Medium: document-based, and UNI does it.
- GPIO5 can wake through a clock-chip alarm but needs the internal pull-up; IDF keeps it active for ext1 pins in sleep.

## 7. I2C bus

SDA GPIO47, SCL GPIO48, 4.7k pull-ups (SCH; high).

| 7-bit address | Part | Max speed |
|---|---|---|
| 0x18 | ES8311 codec | 400 kHz |
| 0x51 | PCF85063A clock | 400 kHz (RTC) |
| 0x70 | SHTC3 sensor | 1 MHz (SHT) |
| 0x38 | FT6336 touch, touch variant only | 400 kHz |

- WS and FW run at 300 kHz. 400 kHz is allowed by every part. Confidence high.
- **The audio rail must be on (GPIO42 low) before any I2C access, including the clock chip.** UNI `clock.cpp` reports that with the rail off both lines sit low and nothing answers. UNI explains this by pull-ups on that rail; SCH shows them on permanent 3V3. The unpowered codec clamping the lines would also explain it (derived). HA saw the same on another board. Trust the observation and the rule; the cause is open. How long the rail needs is not stated by HA.
- Consequence: if the codec's supply is ever switched off while awake, clock and sensor are gone too.

## 8. E-paper

Controller SSD1681, panel class GDEH0154D67 (Waveshare "1.54 inch V2").

### 8.1 Bus

- SPI mode 0, most significant bit first, 4-wire with D/C. The board ties the bus-select pin low (SCH R48). High.
- Clock: **20 MHz maximum** for writing, 2.5 MHz for reading (PANEL 3.3, SSD table 11-1). WS code sets 40 MHz, out of specification. UNI runs at 10 MHz. **Use 10 MHz**: 5000 bytes take 4 ms. High.
- CS high for at least 100 ns between transfers; CS 20 ns before the first and after the last clock; data stable 10 ns before and 40 ns after the clock edge (PANEL 3.3).
- D/C low for the command byte, high for its data.

### 8.2 BUSY and reset

- BUSY high = busy: send nothing except after a hardware reset (PANEL note 1.5-4). High.
- BUSY rises shortly after a command: wait 1 ms before the first check (UNI).
- After the deep-sleep command BUSY **stays high**. Never wait for it there. Only a hardware reset ends deep sleep (SSD command 10h). High.
- Reset: low 10 ms, high 10 ms (PANEL 4.2). WS: high 50, low 20, high 50 ms. Both work; the datasheet values are enough.
- Bound every wait. Suggested limits: 100 ms after resets, 5 s for a full and 2 s for a partial refresh (UNI). FW limits at 5 s.

### 8.3 Image memory

- 25 bytes per row, 200 rows, 5000 bytes. Bit **1 = white**, 0 = black (SSD command 24h). Most significant bit is the left pixel. High.
- Column addresses count bytes (0 to 0x18), rows count lines (0 to 0xC7). Set both counters (0x4E, 0x4F) before every image write.
- Two banks: 0x24 is the new image, 0x26 the old one that a partial refresh compares against.
- Software reset (0x12) and deep-sleep mode 1 keep the memory. Switching the rail off loses it, so the next refresh must be full.

### 8.4 Recommended sequence: built-in waveform

Sources: SSD command table and figure 8-1; PANEL 4.2; the same register values in GX and UNI. Two independent sources, confidence high. It needs no waveform table and follows the panel's temperature sensor.

**Initialise** (after power-up and after every deep sleep)

| Step | Command | Data | Meaning |
|---|---|---|---|
| 1 | hardware reset | | low 10 ms, high 10 ms, wait until not busy |
| 2 | 0x12 | | software reset; wait 10 ms and until not busy |
| 3 | 0x01 | C7 00 00 | 200 lines, top to bottom |
| 4 | 0x11 | 03 | both counters count up, x first |
| 5 | 0x44 | 00 18 | columns 0 to 24 (bytes) |
| 6 | 0x45 | 00 00 C7 00 | rows 0 to 199 |
| 7 | 0x3C | 05 | border stays white |
| 8 | 0x18 | 80 | internal temperature sensor |

**Full refresh**

| Step | Command | Data |
|---|---|---|
| 1 | 0x4E; 0x4F | 00; 00 00 |
| 2 | 0x24 | 5000 bytes |
| 3 | 0x4E; 0x4F | 00; 00 00 |
| 4 | 0x26 | the same 5000 bytes |
| 5 | 0x22 | F7 |
| 6 | 0x20 | wait until not busy |

**Partial refresh** (only if 0x26 holds what is on the glass)

| Step | Command | Data |
|---|---|---|
| 1 | 0x4E; 0x4F; 0x24 | 00; 00 00; new image |
| 2 | 0x22 | FF, or FC to keep the panel voltages on |
| 3 | 0x20 | wait until not busy |
| 4 | 0x4E; 0x4F; 0x26 | 00; 00 00; the same new image |
| 5 | 0x4E; 0x4F; 0x24 | 00; 00 00; the same new image |

Steps 4 and 5: UNI and FW (recorder/src/display/epaper_driver_bsp.cpp:384-388) saw old images return on the next refresh when the banks were not brought in line; GX also writes the image again after a refresh. UNI needed both banks. Confidence high for bank 0x26, medium for the second write to 0x24.

**Power down**

| Step | Command | Data |
|---|---|---|
| 1 | 0x22; 0x20 | 83; wait until not busy. Only if voltages were left on |
| 2 | 0x10 | 01 (memory kept). Do **not** wait for BUSY |
| 3 | only if the rail goes off | GPIO9 to 13 low or high-impedance, then GPIO6 high |

SSD lists 03 for "voltages and clock off"; GX and UNI send 83, which enables the clock first. Use 83.

**What each 0x22 value leaves on** (SSD command 22h; values marked * are combined from the bit meanings, used by GX or UNI)

| Value | Does | Panel voltages afterwards |
|---|---|---|
| B1 / B9 | read temperature, load waveform for mode 1 / 2 | off |
| C0 | clock and voltages on | **on** |
| 83* | voltages and clock off | off |
| C7 / CF | refresh mode 1 / 2 with the loaded waveform | off |
| F7 / FF | temperature, built-in waveform, refresh mode 1 / 2 | off |
| FC* | as FF, but leave everything on | **on** |

Never remove the rail or sleep for long with the voltages on.

### 8.5 Alternative: the vendor's waveform tables

Only needed for faster partial refresh. Bytes from EPD-LIB (permissive licence); WS and FW use the same bytes. One source.

Differences from 8.4: 0x3C is 01; after 0x18 send 0x22 B1, 0x20, wait; then load the full table; full refresh uses C7.

Load a table: 0x32 with bytes 0 to 152, wait until not busy, 0x3F with byte 153, 0x03 with byte 154, 0x04 with bytes 155 to 157, 0x2C with byte 158.

| Bytes | Full table | Partial table |
|---|---|---|
| 0 to 11 | 80 48 40, then 9 x 00 | 00 40, then 10 x 00 |
| 12 to 23 | 40 48 80, then 9 x 00 | 80 80, then 10 x 00 |
| 24 to 35 | 80 48 40, then 9 x 00 | 40 40, then 10 x 00 |
| 36 to 47 | 40 48 80, then 9 x 00 | 00 80, then 10 x 00 |
| 48 to 59 | 12 x 00 | 12 x 00 |
| 60 to 66 | 0A 00 00 00 00 00 00 | 0F 00 00 00 00 00 00 |
| 67 to 73 | 08 01 00 08 01 00 02 | 01 01 00 00 00 00 00 |
| 74 to 80 | 0A 00 00 00 00 00 00 | 7 x 00 |
| 81 to 143 | 63 x 00 | 63 x 00 |
| 144 to 152 | 22 22 22 22 22 22 00 00 00 | 22 22 22 22 22 22 00 00 00 |
| 153 (0x3F) | 22 | 02 |
| 154 (0x03) | 17 | 17 |
| 155 to 157 (0x04) | 41 00 32 | 41 B0 32 |
| 158 (0x2C) | 20 | 28 |

Partial set-up: hardware reset, load the partial table, 0x37 with 00 00 00 00 00 40 00 00 00 00 (lets the controller swap banks in mode 2), 0x3C 80, 0x22 C0, 0x20, wait. Each refresh: write 0x24, 0x22 CF, 0x20, wait, then rewrite 0x26 as above. The vendor does not resend 0x01, 0x11, 0x44 and 0x45 after that reset although a reset clears them: resend them.

The vendor's full set-up also draws bottom to top (0x01 C7 00 01, 0x11 01, 0x45 C7 00 00 00, 0x4F C7 00). Same picture, different row order. Do not mix the two.

### 8.6 Times, temperature, care

| Item | Value | Source |
|---|---|---|
| Full refresh | 2 s nominal, 2.51 s measured | DOC; GX |
| Partial refresh | 0.3 s nominal, 0.46 s measured | DOC; GX |
| Panel voltages on / off | 96 ms / 141 ms | GX |
| Operating temperature | 0 to 50 C (operating test: 0 to 40 C) | PANEL 3.1; 2.2 |
| Storage | -25 to 60 C, store with a white image | PANEL 3.1; 2.2 notes |
| Charge per update | 8 mAs at 25 C | PANEL 3.4 |
| Panel deep sleep | 2 uA | PANEL 3.4 |

Refresh at least once in 24 hours when in use, and use a full refresh regularly against ghosting (PANEL section 9 for the 24 hours; the rest is general practice). Never interrupt a running refresh (SSD command 20h).

## 9. Codec and amplifier

### 9.1 Connections and clocks

| Signal | GPIO | Codec pin |
|---|---|---|
| MCLK | 14 | MCLK |
| BCLK | 15 | SCLK |
| LRCK | 38 | LRCK |
| Data to ESP | 16 | ASDOUT |
| Data to codec | 45 | DSDIN |
| Amplifier enable | 46 | (NS4150B CTRL) |

- Source: SCH "Codec"; WS `08_Audio_Test` board config; UNI. High.
- ESP is I2S master, codec is slave. Standard I2S (Philips), 16 bit, two slots.
- MCLK = 256 x sample rate: 4.096 MHz at 16 kHz, 6.144 MHz at 24 kHz. BCLK = 32 x sample rate. High (CODEC-DEV clock table, UNI).
- Record and play share one clock pair, so both run at the same rate at the same time. Changing rate means setting the clock registers again.
- **Microphone is analog**, on MIC1P with MIC1N tied to ground through a capacitor (SCH "PA&SPEAKER&MIC"). Leave the digital-microphone bit off (register 0x14 bit 6 = 0). High.
- One microphone: the sound is in the **left** slot (FW recorder/src/app/record.cpp:162-168; UNI). The right slot carries silence or the playback reference, depending on 0x44. High.
- MCLK must be running before the registers are written; the rail must be on before both.
- Codec identity: registers 0xFD and 0xFE read 0x83 and 0x11 (CODEC-DEV, ES). Read each on its own: reading both in one
  transfer did not give these values on the owner's board (2026-12-24), so a healthy codec was reported as silent.

### 9.2 Register order

From CODEC-DEV `es8311.c`, Apache-2.0. If this table is turned into code, keep the notice. UNI uses the same values on this board. Confidence high. Values are hexadecimal.

**A. Open**

| Step | Register = value | Purpose |
|---|---|---|
| 1 | 44 = 08, then 44 = 08 again | I2C noise filter. The first write after power-up may fail: ignore its result, check the second |
| 2 | 01 = 30, 02 = 00, 03 = 10, 16 = 24, 04 = 10, 05 = 00 | Clock and gain defaults |
| 3 | 0B = 00, 0C = 00, 10 = 1F, 11 = 7F | Power-up timing, bias |
| 4 | 00 = 80 | Run, slave mode |
| 5 | 01 = 3F | All clocks on, MCLK from the pin |
| 6 | 06: clear bit 5 | BCLK not inverted |
| 7 | 13 = 10, 1B = 0A, 1C = 6A | Output drive, microphone high-pass |
| 8 | 44 = 08 | Right slot without playback reference. (58 puts the DAC signal in the right slot, for echo cancelling) |

**B. Format and clock** (MCLK = 256 x rate, 16 bit)

| Register | 16 kHz | 24 kHz |
|---|---|---|
| 09, 0A | 0C | 0C |
| 02 | 00 | 00 |
| 05 | 00 | 00 |
| 03 | 10 | 10 |
| 04 | **20** | **10** |
| 07 | 00 | 00 |
| 08 | FF | FF |
| 06 | 03 | 03 |

**C. Start**

| Step | Register = value | Purpose |
|---|---|---|
| 1 | 00 = 80, 01 = 3F | Run |
| 2 | 09 = 0C to play (4C mutes), 0A = 0C to record (4C mutes) | Bit 6 mutes a direction |
| 3 | 17 = BF | Microphone volume 0 dB |
| 4 | 0E = 02 | Microphone amplifier and converter on |
| 5 | 12 = 00 | DAC on |
| 6 | 14 = 1A | Analog input on, analog gain 30 dB |
| 7 | 0D = 01 | Analog supply on |
| 8 | 15 = 40 | Microphone volume ramp |
| 9 | 37 = 08 | DAC ramp |
| 10 | 45 = 00 | Pin pulls off |
| 11 | 16, 32, 31 | Microphone gain, playback volume, mute (below) |

**D. Stop** (amplifier off first)

32 = 00, 17 = 00, 0E = FF, 12 = 02, 14 = 00, 0D = FA, 15 = 00, 02 = 10, 00 = 00, 00 = 1F, 01 = 30, 01 = 00, 45 = 00, 0D = FC, 02 = 00.

BSP uses a slightly different start: 00 = 1F, wait 20 ms, 00 = 00, 00 = 80, and 17 = C8. Either works; do not mix.

### 9.3 Levels

Unless noted: ES register pages 0x16, 0x31, 0x32 and CODEC-DEV; confidence high.

- Playback volume 0x32: 00 = -95.5 dB, BF = 0 dB, FF = +32 dB, 0.5 dB per step (ES). Stay at or below BF to avoid clipping.
- Playback mute: 0x31 bits 6 and 5 set.
- Microphone digital gain 0x16: 0 to 7 = 0 to 42 dB in 6 dB steps, on top of the 30 dB analog gain. WS recording example, UNI and FW (recorder/src/audio/audio_bsp.c:56) end at 7 (42 dB). The WS echo example asks for 15 dB, which becomes 12. Start with 7, then check for clipping by ear and by meter.

### 9.4 Amplifier

Unless noted: SCH "PA&SPEAKER&MIC" and AMP; confidence medium.

- NS4150B on the audio rail. CTRL high (above 1.2 V) = on, low (below 0.2 V) = off (AMP table 2).
- AMP lists start-up 30 ms, wake 35 ms, shutdown 80 ms. That sheet is for the NS4150, not the "B" version, and prints the last two in the "minimum" column. AMP-B, the sheet of the right part, says 120 ms start-up and 80 ms shutdown. The 80 ms are a minimum, the 120 ms typical. We use 100 and 200.
- Observed on a board: a sound after 80 ms of lead-in silence was faint, after **200 ms** it had full level (FW recorder/sounds.h:179-180, measured with a microphone). One source, but measured. Use 200 ms from cold, less if the codec stays open.
- Turn on: codec started and sending silence, then GPIO46 high, then 200 ms silence, then sound. Turn off: play out silence, GPIO46 low, wait 80 ms, then stop the codec, then the rail. The order amplifier last on, first off is standard practice against clicks (derived; CODEC-DEV also switches the amplifier off before the codec).
- Keep GPIO46 low while recording without playback.

## 10. SD card

Unless noted: SCH "SD_Card"; confidence high for wiring, medium for advice.

- SDMMC host, **1-bit**, CLK 39, CMD 41, D0 40 (SCH "SD_Card", WS `04_SD_Card`, UNI). High.
- D1 and D2 are not routed. D3 has a 10k pull-up but no GPIO. SPI mode is therefore impossible: there is no chip select. SCH only: one source, but both working firmwares use 1-bit SDMMC.
- 10k pull-ups on CLK, CMD, D0. Enough: SD needs pull-ups on CMD and data (IDF `docs/en/api-reference/peripherals/sd_pullup_requirements.rst`).
- Clock: 400 kHz for start-up, 20 MHz default speed, 40 MHz high speed (IDF `docs/en/api-reference/peripherals/sdmmc_host.rst`). WS and FW use 40 MHz. All three pins go through the GPIO matrix, as always on the S3. **Start at 20 MHz**: about 2 MB/s, far above the 32 kB/s of a 16 kHz recording. Go to 40 MHz only after a test with several cards.
- No card-detect signal (the switch goes to ground). Presence = the card answers.
- Power cannot be switched. After a failed start, clock out at least 74 cycles again (SD Physical Layer Simplified Specification, card initialisation) and retry; a card that hangs needs removal or a full power-off.
- Unmount before sleep. The idle card keeps drawing its own standby current.

## 11. Clock chip (PCF85063A)

Unless noted: RTC sections 8 and 9; confidence high. Board wiring: SCH "RTC", confidence high.

Address 0x51, up to 400 kHz.

| Register | Content |
|---|---|
| 00 Control_1 | bit 5 STOP; bit 1 = 1 for 12-hour mode; bit 0 capacitor 0 = 7 pF, 1 = 12.5 pF. Write 58 for software reset |
| 01 Control_2 | bit 7 alarm interrupt on; bit 6 alarm flag (write 0 to clear); bit 3 timer flag; bits 2 to 0 clock output |
| 04 Seconds | **bit 7 = oscillator stopped: 1 = time is not valid**; bits 6 to 0 BCD |
| 05, 06 | Minutes, hours (24-hour mode), BCD |
| 07, 08, 09, 0A | Day, weekday 0 to 6, month 1 to 12, year 0 to 99, BCD |
| 0B to 0F | Alarm second, minute, hour, day, weekday. Bit 7 = 1 switches that field off |
| 10, 11 | Timer value, timer mode |

- Mask unused bits when reading (minutes 7F, hours 3F, day 3F, weekday 07, month 1F). Read 04 to 0A in one transfer so the values belong together.
- Setting time: STOP = 1, write 04 to 0A in one transfer with bit 7 of seconds = 0, STOP = 0.
- After power is first applied the crystal needs 0.2 to 2 s; until then the flag cannot be cleared (RTC 8.3.1.1).
- Two flags matter: also reject impossible dates.
- The board has two external 22 pF capacitors (SCH "RTC"), which add to the internal ones. The crystal type is not given. Leave bit 0 at its default; expect to measure drift. One source, medium.
- Interrupt: open drain, low, GPIO5, no external pull-up. It can wake the chip from deep sleep. It **cannot** switch the board on: it does not reach the power circuit.
- It keeps time from the battery when the board is off. Without a battery and without USB, time is lost.

## 12. Temperature and humidity sensor (SHTC3)

Unless noted: SHT table 5 (times) and section 5 (commands); confidence high.

Address 0x70. Commands are 16 bit.

| Step | Command | Wait |
|---|---|---|
| Wake | 3517 | 240 us |
| Measure, temperature first, no clock stretching | 7866 | 12.1 ms |
| Read | 6 bytes: T high, T low, checksum, RH high, RH low, checksum | |
| Sleep | B098 | |

- Identity: EFC8. Reset: 805D.
- Checksum: CRC-8, polynomial 31, start FF.
- T = -45 + 175 x raw / 65536 C. RH = 100 x raw / 65536 %.
- The board warms the sensor. WS subtracts 4 C. One source, unverified: calibrate or label the value as approximate.

## 13. Battery and charging

Unless noted: SCH "&ADC" and "VBAT"; confidence high for wiring, medium for measuring advice.

- GPIO4 = ADC1 channel 3, attenuation 12 dB, 12 bit, factory calibration (curve fitting). Cell voltage = pin voltage x 2 (SCH R21, R38). High. ADC1 works while Wi-Fi is on.
- A full cell gives 2.1 V at the pin, inside the 0 to 2.9 V range (S3 ADC table). Error up to +/-50 mV at the pin, so **+/-100 mV at the cell** before own calibration.
- UNI measured one board about 2 % low (4.085 V shown, about 4.17 V real). One source: do not hard-code; allow a per-device factor.
- The 100 nF capacitor with 100k source resistance settles in about 50 ms (derived). The divider is always connected and draws about 10 uA.
- Measure at rest: no Wi-Fi, sound, card write or panel refresh; average several readings. With USB connected the reading is the charging voltage, not the state of charge.
- Plausible range 2.8 to 4.5 V. Without a battery on USB the reading is not defined.

**Voltage to percent.** No reliable curve is published for this board or cell. WS uses a straight line from 3.0 V (0 %) to 4.12 V (100 %) in `11_FactoryProgram/components/port_bsp/port_adc.cpp`. A lithium cell is not linear, so the middle of that line is wrong. Take these as end points only and build the curve from a logged discharge of a real board: voltage at rest against time at constant load. Until then show coarse steps. Low confidence, one source.

- The 3V3 converter needs some headroom: with a 3.31 V output, the rail starts to follow the battery below roughly 3.4 V (derived). So 3.4 V is a sensible "empty".

**Charging**

- ETA6098 charger, set to about 0.2 A by R35 = 820k (table on SCH). Do not expect fast charging. DOC FAQ gives full charge in under an hour for the vendor's cell.
- The red LED is driven by the charger alone. **No GPIO sees the charge state, and none sees USB voltage** (SCH; UNI agrees on USB voltage).
- What software can know: a computer is connected (section 15); voltage rises or stays near 4.2 V. A plain charger with a full battery looks like battery operation (UNI). Word the interface accordingly.

## 14. LED

Unless noted: SCH, LED L2; confidence high.

- Green: GPIO3, **low = on**, 24k in series, so dim (about 0.05 mA; derived). SCH; XZ and FW config agree. High.
- Red: charger only, not controllable.
- For "off" drive high or make the pin an input. In deep sleep an unheld pin floats, so the LED is off.

## 15. USB

Unless noted: TRM chapter 33 and the named IDF files; confidence high.

- Native USB on GPIO19 (D-) and 20 (D+). No USB-UART chip. The USB Serial/JTAG unit gives serial port, flashing and reset without buttons. USB-OTG shares the same pins; only one of them can use the internal PHY (TRM USB chapters). High.
- Configuring GPIO19 or 20 as ordinary pins cuts off the port. Recovery: hold BOOT at power-on.
- **Deep sleep:** controller and PHY are off, the port disappears from the computer and returns on wake (IDF `docs/en/api-guides/usb-serial-jtag-console.rst`). High. Light sleep also stops it, and the computer may not reconnect by itself.
- **Detect a computer:** a USB host sends a start-of-frame packet every 1 ms. The unit has a raw interrupt flag and a frame counter for it (TRM chapter 33). IDF's connection check uses this: it assumes "connected" at start and changes only after more than 3 ms without a packet (IDF `components/esp_driver_usb_serial_jtag/src/usb_serial_jtag_connection_monitor.c`). High.
- So wait some ticks after start before believing "connected". A charger or power bank sends no packets. A sleeping computer stops sending them as well.
- Opening the port on a computer can reset the chip through the control lines. That is a core reset (TRM table 7.1-1).

## 16. Memory

Unless noted: PICO table 1-1 and pin table for the part; WS `sdkconfig.defaults` for settings that work; IDF `docs/en/api-guides/flash_psram_config.rst` for modes. Confidence high for the part, medium for advice.

- Flash 8 MB, quad, 3.3 V. PSRAM 8 MB, **octal**, 3.3 V (PICO table 1-1). High.
- Settings: PSRAM octal, 80 MHz; flash 80 MHz, 8 MB. WS builds with QIO flash and octal PSRAM at 80 MHz. FW uses DIO flash. DIO always works and is the safe first choice; QIO is faster (WS shows it works here).
- WS sets the flash size to **4 MB** in its V2 examples. The chip has 8 MB: set 8 MB.
- 120 MHz modes are not needed and are experimental for PSRAM in IDF. Avoid.
- The N8R8 is rated for -40 to **65 C** (PICO table 1-1).
- Octal PSRAM uses GPIO33 to 37.
- Wi-Fi, flash writes: code or data in flash or PSRAM is not reachable while flash is written, unless configured otherwise. Audio interrupt data belongs in internal memory.

## 17. Deep sleep and resets

### 17.1 What a hold does

- A held pin keeps its state whatever the registers say, through deep sleep and through core resets (TRM 6.9). High.
- GPIO0 to 21 are RTC pins: a pin hold alone is enough in deep sleep. GPIO26 to 48 are digital: they also need the **global** deep-sleep hold (TRM 6.9; IDF `components/esp_driver_gpio/include/driver/gpio.h`). High.
- Releasing a hold makes the pin output whatever the registers say. After a wake that is "input", so GPIO17 would drop. High (same IDF header, hold-release note).
- The task that starts deep sleep needs its stack in **internal** memory; otherwise IDF refuses or aborts (IDF `docs/en/api-reference/system/sleep_modes.rst`; `components/esp_hw_support/sleep_gpio.c`). High.
- IDF v6.1.1 releases only the wake pins at start-up, not GPIO17 (`components/esp_hw_support/sleep_gpio.c`). High, by reading.

### 17.2 What to hold

| Pin | Held level | Needed? |
|---|---|---|
| GPIO17 | high | **Always.** Floating means power-off through R66 |
| GPIO6 | high (rail off) | Optional: R71 does it. Required **low** if the panel stays powered |
| GPIO42 | high (rail off) | Optional: R73 does it |
| GPIO9, GPIO11 | high | Only if the panel stays powered in its own deep sleep |
| GPIO46 | low | Not needed: R69, and its rail is off |

WS holds 17 only. FW holds 6, 42, 17. UNI holds 17, 6 (low), 9 and 11.

**Panel rail in sleep: two working designs**

| | Rail off (FW) | Rail on, controller asleep (UNI) |
|---|---|---|
| First refresh after wake | full, about 2.5 s with flashing | partial, about 0.5 s |
| Panel current | none | about 2 uA |
| Risk | none known | relies on two more held pins |

2 uA is negligible beside the rest of the board, so the second gives the better experience; the first is simpler. Both pictures stay visible.

### 17.3 Restart, crash, watchdog

| Event | Reset type (TRM table 7.1-1) | GPIO17 without hold | GPIO17 with hold |
|---|---|---|---|
| Software restart, main watchdogs, USB reset | core | goes to input: battery board may switch off | stays high |
| Deep-sleep wake | core | goes to input | stays high |
| Brownout, super watchdog, RTC watchdog system reset | system or chip | battery board may switch off | the hold is not guaranteed to survive: board may switch off |

**So keep GPIO17 held all the time, not only in sleep.** Set it high, then hold it, right after start. A crash or an update then cannot switch the battery off. To power off: release the hold, then drive low. Derived from TRM 6.9 and table 7.1-1; medium; no firmware read here is known to do it while awake. Check it on a board.

### 17.4 Currents

Confidence: high for the chip, low for the board (one vendor statement, conditions not given).

Chip alone: 7 uA in deep sleep, 8 uA with RTC peripherals (PICO table 3-9). Whole board: about 1 mA (DOC FAQ). The difference is board parts: card, converter, divider, codec leakage. Expect days, not months.

## 18. Brownout

- Detector on by default in IDF, level 7, about 2.44 V (IDF `components/esp_hw_support/power_supply/port/esp32s3/Kconfig.power`, which calls its values estimates). TRM 10.3.4.4 says 2.7 V default. Trust the setting that IDF writes.
- Keep it on. It protects flash and card from writes at low voltage.
- On battery a brownout can end in power-off (17.3).
- Peaks come from Wi-Fi, amplifier and refresh together. Avoid starting all three at once on a low battery.

## 19. Orders with timings

Each order joins the facts of sections 5 to 18; their sources apply. Pin polarity and panel order: high. The combined order as a whole: medium, because no source lists it complete. FW and UNI each use most of the sleep and wake order (FW recorder/src/app/sleep.cpp:26-128, UNI `power.cpp`).

"min" is a datasheet value, "used" comes from working firmware, "sugg." is a suggestion of this sheet.

### 19.1 Power-up

| # | Step | Time |
|---|---|---|
| 1 | GPIO17: level high, then output, then hold | first thing the firmware does |
| 2 | GPIO46 low, GPIO45 low. GPIO9 to 13, 14, 15, 38 low or input | before any rail |
| 3 | Read the reset reason and wake cause | |
| 4 | GPIO6 low (panel rail on) | then 10 ms min; 200 ms used by FW |
| 5 | GPIO42 low (audio rail on) | then 5 ms used for I2C, 20 ms for the codec (UNI) |
| 6 | Start I2C at 300 or 400 kHz; read the clock, check the validity bit | |
| 7 | Panel: CS and reset high, reset low 10, high 10 ms, initialise (8.4) | wait until not busy |
| 8 | Card: 1-bit, 20 MHz | |
| 9 | Start MCLK, then codec registers | when sound is needed |
| 10 | Check flash and PSRAM size (V2 = 8/8) | any time after 1 |
| 11 | Read the battery | 50 ms after start, before loads |

### 19.2 To deep sleep

| # | Step | Time |
|---|---|---|
| 1 | Wake buttons released? Check, wait, check again | 50 ms used (FW) |
| 2 | Finish recording and files. Draw the sleep picture, wait until not busy | 0.5 to 2.6 s |
| 3 | Buttons again: if pressed, cancel | |
| 4 | Wi-Fi and Bluetooth off | |
| 5 | GPIO46 low | 80 ms (AMP) |
| 6 | Codec stop registers (9.2 D), **then** I2S clocks off | rail still on |
| 7 | Unmount the card | |
| 8 | Last I2C work: sensor to sleep, alarm set and flag cleared | needs the audio rail |
| 9 | Panel: voltages off (0x22 83), then 0x10 01 | about 150 ms; no BUSY wait after 0x10 |
| 10 | GPIO14, 15, 38, 45 low or input, then GPIO42 high | |
| 11 | Panel off design: GPIO9 to 13 low or input, then GPIO6 high. Panel on design: GPIO6 low, GPIO9 and 11 high | |
| 12 | GPIO17 still high and held. Hold the other pins from 17.2; global deep-sleep hold if any is above GPIO21 | |
| 13 | Wake sources: ext1 any-low on 18 (and 0, 5 if wanted), timer | |
| 14 | Start deep sleep from a task with an internal stack | |

### 19.3 Wake

| # | Step |
|---|---|
| 1 | GPIO17: level **high**, output. Only then may its hold be released; better leave it held |
| 2 | Other held pins: write the **held** level and make them outputs, then release the hold. GPIO17 last if it is released at all (FW recorder/src/app/sleep.cpp:26-40) |
| 3 | Read wake cause and ext1 pin status. A short press may already be over: use the status, not the pin level |
| 4 | Return wake pins from RTC to ordinary use before reading them (IDF sleep_modes.rst) |
| 5 | Continue as power-up from step 4. If the panel stayed powered: reset, initialise, partial refresh is allowed |
| 6 | Timer wake with little to do: go back to sleep without touching rails or holds |

The dangerous case is a **timer wake on battery**: no finger is on the button, so any gap in GPIO17 switches the board off. A button wake hides that mistake.

### 19.4 Power off

Finish files and panel as for sleep, wait for PWR release, release the hold on GPIO17, drive it low. If still running after 2 s, USB is connected: go to deep sleep instead.

## 20. Contradictions

| Topic | One side | Other side | Trust |
|---|---|---|---|
| GPIO18 | DOC pin table calls it "PA EN" | SCH, WS code, UNI: PWR button | SCH |
| I2C pull-up supply | UNI: on the audio rail | SCH: on 3V3 | SCH for the wiring, UNI for the effect: rail on first |
| Panel SPI clock | WS and FW: 40 MHz | PANEL, SSD: 20 MHz max | Datasheets. Use 10 MHz |
| 0x11 = 01 | PANEL flow chart: Y up, X down | PANEL and SSD command tables: X up, Y down | Command tables |
| Voltages off | SSD: 0x22 = 03 | GX, UNI: 83 | 83 (works, includes the clock) |
| Old image bank | WS partial example: only 0x24 | GX, UNI, FW: also 0x26 | Write both |
| Border 0x3C | EPD-LIB: 01 | GX, UNI: 05 | 05 with built-in waveform, 01 with vendor table |
| Panel rail in sleep | FW: off | UNI: on | Both work, see 17.2 |
| Held pins | WS: 17 | FW: 6, 42, 17. UNI: 17, 6, 9, 11 | 17 is required, the rest follows the design |
| BOOT as wake pin | WS, UNI: yes | FW: no | Either. Choice of interface |
| When start-mode pins are read | S3: chip reset | PICO: system reset | S3, the later wording. Neither includes deep-sleep wake |
| Rail settle | FW: 200 ms | UNI: 5 to 20 ms; SSD: 10 ms | Datasheet for the panel; 20 ms plus retry for the codec |
| Refresh time | DOC: 2 s / 0.3 s | GX: 2.51 s / 0.46 s | GX (measured) |
| Panel temperature | PANEL 3.1: 0 to 50 C | PANEL 2.2: tested 0 to 40 C | Plan for 0 to 40 C |
| Amplifier delay | AMP: 30 to 35 ms | FW: 200 ms needed | 200 ms (measured, includes the codec) |
| Microphone volume 0x17 | CODEC-DEV: BF | BSP: C8 | BF |
| Brownout level | IDF: 2.44 V | TRM: 2.7 V | IDF, it writes the register |
| Flash size | WS settings: 4 MB | PICO, DOC: 8 MB | 8 MB |
| Battery empty | WS: 3.0 V | Derived: 3.3 V rail starts to sag below about 3.4 V | 3.4 V until measured |

## 21. Facts with only one source

Highest risk first.

1. The 5 ms wait after switching the audio rail on (UNI). We wait 20 ms. (That I2C is dead without the rail has a second source now: HA.)
2. Allowed gap in the battery hold, about 100 us (derived estimate).
3. Holding GPIO17 while awake protects against restarts (derived from TRM, not seen in use).
4. Codec rail settle time (UNI, FW differ; no datasheet value).
5. 200 ms lead-in of the amplifier (FW); the sheet asks for 120 ms (AMP-B).
6. Custom waveform tables (vendor only). Avoided by the built-in waveform.
7. Second write to bank 0x24 after a partial refresh (UNI).
8. V1 details, and that both revisions share a pin map (vendor only; no V1 schematic).
9. SD D3 not connected to a GPIO; no card detect (SCH).
10. No external pull-up on GPIO5 (SCH).
11. Charger status only on the red LED; 0.2 A charge current (SCH; no ETA6098 datasheet found).
12. Battery reading 2 % low (UNI, one board).
13. Voltage-to-percent end points (WS). A real curve is missing and must be measured.
14. Clock crystal load, external 22 pF capacitors (SCH).
15. Sensor offset of 4 C (WS).
16. Board sleep current about 1 mA, charge time (DOC).

## 22. Traps

1. GPIO17 late, low for a moment, or released before its level is set: the board dies on battery. It works on USB, so tests on USB do not show it.
2. Timer wake on battery is the real test of the hold. Button wake hides mistakes.
3. Rails are **low = on**, the hold is **high = on**.
4. No I2C, not even the clock, while the audio rail is off.
5. BUSY stays high after the panel's deep-sleep command: an unbounded wait hangs for ever.
6. After a partial refresh both image banks must be brought in line, or old pictures return.
7. Full refresh after every loss of the panel rail.
8. Driving panel or codec pins high while their rail is off feeds the part through its inputs.
9. PSRAM set to quad on V2, or octal on V1: no memory, or no start.
10. GPIO33 to 37 belong to the PSRAM.
11. GPIO45 is a start-mode pin and codec data: never high at chip reset.
12. First codec write after power-up may fail. Send it twice.
13. Codec registers without MCLK do not take effect.
14. The first 200 ms of sound from cold are lost or faint.
15. The two slots of a recording are not two microphones: use the left one.
16. SD in SPI mode cannot work here.
17. Sleeping with a button pressed wakes at once, in a loop.
18. A deep-sleep call from a task with its stack in PSRAM fails.
19. USB port vanishes in deep sleep. During development stay awake while a computer is connected, or keep BOOT at hand.
20. "Computer connected" is reported as true for a moment after start.
21. No signal says "charging" or "USB voltage present".
22. WS examples set 4 MB flash and 40 MHz panel clock. Do not copy either.

## 23. Check first on a real board

**Seen on the owner's board, 2026-12-24 and 25** (one board; self-test and `verify`):

- Clock chip, codec, screen, buttons, light, card, battery reading, microphone and speaker answer. With the 20 ms wait after the sound supply the
  clock chip answered at every start.
- The chip reports itself as ESP32-S3-PICO-1.
- **USB can hang at a restart** if the program sets up the main clock a second time (`CONFIG_ESP_SYSTEM_BBPLL_RECALIB`, on by
  default): twice in 70 quick restarts, and earlier in the checks. The program keeps running, and USB returns after the next
  deep sleep. With the setting off: 214 restarts without a hang. ESP-IDF's help advises "off" for boot loaders from v5.2 on.
- The development image woke from deep sleep by its timer after 99 s (set to 100).


In this order, with a battery, a USB supply and a meter:

1. Chip reports 8 MB flash and 8 MB PSRAM.
2. Hold PWR on battery: how long until the board stays on by itself?
3. Software restart, forced crash and watchdog on battery: does the board stay on?
4. Timer wake on battery, ten times.
5. I2C scan with the audio rail on, then off.
6. Full, then ten partial refreshes, then sleep and wake.
7. Sleep current with and without a card, with the codec rail off and on. This also answers the leakage question in 5.4.
8. Battery reading against the meter at two voltages.
