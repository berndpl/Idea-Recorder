# Notices

This project is under the **PolyForm Noncommercial License 1.0.0**, see [LICENSE](LICENSE): anyone may use, change and pass it
on for noncommercial purposes. The source is open to read, but this is not an "open source" license, because those also allow
commercial use. Whoever passes on a copy also passes on the license, or its address, and the line `Required Notice:` in it.

This page lists everything else that is in the repository or in the finished image, with its version, source and license. The
full texts are in [licenses/](licenses/). All of them allow being part of a project under these terms, and each stays under its
own license: the noncommercial rule covers only this project's own work. **No MP3 encoder is included**; see the chapter
"Optional: smaller audio files with MP3" in [docs/GUIDE.md](docs/GUIDE.md).

## In the repository

| What | Version | Source | License |
|---|---|---|---|
| FatFs, by ChaN (`third_party/fatfs`) | R0.16 with the fixes of ESP-IDF v6.1.1 | `components/fatfs/src` of ESP-IDF | FatFs license, BSD-style; at the top of `ff.c` |
| minimp3, by lieff (`third_party/minimp3`), a decoder for the radio | commit a86cb039 | github.com/lieff/minimp3 | CC0 1.0, text beside it |
| Barlow Semi Condensed | 1.422, commit dc2940e2 | github.com/jpt/barlow | OFL 1.1, [text](licenses/font-barlow.txt) |
| IBM Plex Mono, by IBM | 2.005, commit 73100777 | github.com/IBM/plex | OFL 1.1, [text](licenses/font-ibm-plex-mono.txt) |
| JetBrains Mono | 2.305, commit 19371302 | github.com/JetBrains/JetBrainsMono | OFL 1.1, [text](licenses/font-jetbrains-mono.txt) |
| Atkinson Hyperlegible, by the Braille Institute | 1.006, commit 1cb31162 | github.com/googlefonts/atkinson-hyperlegible | OFL 1.1, [text](licenses/font-atkinson-hyperlegible.txt) |
| Klee One, by Fontworks (the Japanese, Greek and Cyrillic characters of notes in `core/font/japanese.cpp`) | 1.000, commit 8b053273 | github.com/fontworks-fonts/Klee | OFL 1.1, [text](licenses/font-klee-one.txt) |
| Waveshare ESP32-S3 ePaper 1.54 Case – Chaya2MQTT, by EyJunge1. The case in `Device/Case` is a modified version | published 2026-10-28, variant without a battery | makerworld.com/en/models/3505578 | CC BY-SA 4.0, creativecommons.org/licenses/by-sa/4.0. It covers all of `Device/Case`; the changes are listed in [its README](../Case/README.md) |

The fonts were converted into pictures of single letters by `tools/bake_fonts.py`; these tables stay under the OFL. IBM
reserves the name "Plex" for the unchanged font, so the converted one is called **MONO** in the settings and `mono_*` in
the code. The licenses of the other four reserve no name.

| Made by | What | Terms |
|---|---|---|
| The owner of the project | The icons of the app Ideas (`Apps/Ideas`), and the design of all sounds. The sounds are calculated by `core/sound`, from a written description. | Released with the project, under its license |
| Howard Hinnant | The calendar arithmetic in `core/time/zone.cpp`, after his description at howardhinnant.github.io/date_algorithms.html | Public domain |
| Espressif Systems (Shanghai) CO LTD | The order and values of the sound chip's settings in `boards/waveshare_154/logic/sound.cpp`, from `device/es8311/es8311.c` of `esp_codec_dev`. The code around them is this project's own | Apache-2.0, [text](licenses/apache-2.0.txt) |
| Waveshare | The table of screen settings in `docs/HARDWARE-FACTS.md`, section 8.5, from their driver `epd1in54_V2.cpp`. The firmware does not use it | MIT-style, [text](licenses/short-texts.txt) |
| Chris Wellons | The number mixer "lowbias32" in `core/ui/sleep.cpp`, which varies the topic pictures and the drawings of recordings, from github.com/skeeto/hash-prospector | Public domain |
| ffmpeg 8 with LAME, from a calculated tone | `tests/online/tone-440hz.mp3`, one second of 440 Hz for the tests of the radio | No rights claimed. The command is at the top of `tests/online/run.py`. |

## In the image, from ESP-IDF v6.1.1 (commit 051e4c4e, Espressif, Apache-2.0)

| What | Version | License |
|---|---|---|
| ESP-IDF itself, and the libraries for Wi-Fi (ec08f0ce), radio (20f1db05), coexistence (c758e7b5) and the Bluetooth controller (0a08c4b3) that Espressif gives out as finished files | v6.1.1 | Apache-2.0, [text](licenses/apache-2.0.txt) |
| espressif/mdns, from components.espressif.com | 1.16.1, commit 890f820c | Apache-2.0 |
| Espressif `esp_tinyusb`, from the [Espressif Component Registry](https://components.espressif.com/components/espressif/esp_tinyusb), used in `boards/waveshare_154/idf/disk_mode.cpp` and `boards/waveshare_154/idf/card.cpp` | 3.0.1 | Apache-2.0, [text](licenses/apache-2.0.txt) |
| TinyUSB, by Ha Thach and contributors, bundled by `esp_tinyusb` | bundled with 3.0.1 | MIT, [text](licenses/tinyusb.txt) |
| Mbed TLS with TF-PSA-Crypto | commit ce3f3485 | Apache-2.0 or GPL-2.0-or-later. **Used under Apache-2.0.** |
| Apache Mynewt NimBLE | commit 544bb668 | Apache-2.0, [notice](licenses/nimble-notice.txt) |
| TinyCrypt, by Intel, inside NimBLE | as in NimBLE | BSD 3-clause, [text](licenses/tinycrypt.txt) |
| lwIP | commit c6f2f878 | BSD 3-clause, [text](licenses/lwip.txt) |
| wpa_supplicant, by Jouni Malinen and contributors | as in ESP-IDF | BSD 3-clause, [text](licenses/wpa_supplicant.txt) |
| FreeBSD net80211, by Sam Leffler, inside the Wi-Fi library | as in ESP-IDF | BSD 2-clause, [text](licenses/short-texts.txt) |
| FreeRTOS kernel, by Amazon | as in ESP-IDF | MIT, [text](licenses/freertos.txt) |
| TLSF memory allocator, by Matthew Conte | commit 2867f688 | BSD 3-clause, [text](licenses/short-texts.txt) |
| HTTP parser, SD card driver, check for undefined behavior, Xtensa headers and HAL | as in ESP-IDF | MIT, ISC, BSD 2-clause, MIT, [texts](licenses/short-texts.txt) |
| picolibc and Newlib, the C library | with the compiler, esp-15.2.0_20251204 | BSD and similar, [picolibc](licenses/picolibc.txt), [Newlib](licenses/newlib.txt). The GPL and AGPL parts named there are test and helper programs and are not in an image. |
| libgcc and libstdc++ | with the compiler | GPL-3.0 with the [runtime exception](licenses/gcc-runtime-exception.txt), which allows images under any license; [GPL-3.0](licenses/gpl-3.0.txt) |
| Certificates of public authorities, from Mozilla | list of 2026-02-11 | MPL-2.0, mozilla.org/MPL/2.0; source: `components/mbedtls/esp_crt_bundle/cacrt_all.pem` of ESP-IDF |

## Services

| Service | Terms |
|---|---|
| Radio streams | The four addresses (`core/radio/stations.h`) belong to their broadcasters: Deutschlandradio (Deutschlandfunk, Kultur, Nova) and ORF (FM4). No terms for this use were found. Only the addresses are listed. Before you sell a product with them, ask the broadcasters. |
| Transcription and insights | Only with the user's own key and consent, under OpenAI's terms |

## Generated audio

| What | Made by | Terms |
|---|---|---|
| Sounds of the Recorder | This project, `core/sound` | This project's license |
| Recordings (WAV) and the compact form for Bluetooth | This project's own code | The recording belongs to whoever made it |
| MP3 copies of recordings | Only with an encoder the builder adds. None is included or downloaded | The encoder's license, see the guide. It covers the encoder, not the recordings |
| Reflections read aloud in the app Ideas | Apple's voices, on the user's own Mac, iPhone or iPad | Apple's terms for macOS allow its system voices for "personal, non-commercial use" ([section 2F](https://www.apple.com/legal/sla/docs/macOS27.pdf), read 2026-12-25), and exclude publishing and nonprofit use. **That is narrower than this project's license**, which also allows schools and charities. The terms for iPhone and iPad were not read; expect the same there. Keep such audio to yourself, and never put it into this repository |
| Reflections read by a voice add-on | A program the user chooses. Ideas contains none | The terms of that program and of its voice |

## How this code was made

The people and programs that wrote this code did not read the firmware that ran on the board before, its build output or
its history. They worked from a written specification, public data sheets and documentation. A separate checker compared
both and found no copied or translated part. Questions about the hardware went to another separate reader, who answered
with bare facts, each with its source ([docs/HARDWARE-FACTS.md](docs/HARDWARE-FACTS.md)).
