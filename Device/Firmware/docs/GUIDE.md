# Setup guide

For noncommercial use, see [LICENSE](../LICENSE).

The Idea Recorder is a small device for spoken notes. This firmware runs on the **Waveshare ESP32-S3-ePaper-1.54 V2**
(ESP32-S3 with 8 MB flash and 8 MB PSRAM, black and white screen, two buttons, microphone, speaker, microSD). The app
**Ideas** for the Mac collects the notes. Without app, network or account it records, plays, lists and deletes.

> The firmware was built and tested in a simulator. Until the checks in [VALIDATE.md](VALIDATE.md) have been made on a real
> board, treat a first installation as an experiment and keep a backup of what is on the board.

1. [Choose a card](#1-choose-a-card)
2. [Get the tools](#2-get-the-tools)
3. [Build](#3-build)
4. [Install](#4-install)
5. [First run](#5-first-run)
6. [Buttons](#6-buttons)
7. [Pairing, networks and time](#7-pairing-networks-and-time)
8. [Online processing](#8-online-processing)
9. [What others can see: known weaknesses](#9-what-others-can-see-known-weaknesses)
10. [Remove credentials, reset, give away](#10-remove-credentials-reset-give-away)
11. [Coming from the earlier firmware](#11-coming-from-the-earlier-firmware)
12. [Optional: smaller audio files with MP3](#optional-smaller-audio-files-with-mp3)
13. [Simulator and tests](#13-simulator-and-tests)

## 1. Choose a card

A microSD card with the file system **FAT32**. Cards from 4 to 32 GB have it as sold; larger ones must be formatted as FAT32
on a computer. The Recorder never formats a card by itself. An hour of recording takes 115 MB, and a recording needs at least
10 MB of free space to start. Use a card of its own: the Recorder makes one folder and leaves your other files alone, but
a card that you often take out is easily damaged.

Switch the Recorder off or let it sleep before you take the card out.

## 2. Get the tools

You need a Mac or Linux computer, about 6 GB of free space, Git, Python 3.10 or newer, and **ESP-IDF v6.1.1** from Espressif.
On a Mac, also the command line tools of Xcode (`xcode-select --install`); on Linux, Clang.

```bash
git clone -b v6.1.1 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git ~/esp-idf-6.1.1
```

```bash
~/esp-idf-6.1.1/install.sh esp32s3
```

```bash
python3 ~/esp-idf-6.1.1/tools/idf_tools.py install cmake ninja
```

In every new terminal window, before you build:

```bash
. ~/esp-idf-6.1.1/export.sh
```

This downloads the compiler, the build tools and Python packages, all in the versions that ESP-IDF v6.1.1 names. The build
itself fetches one more component, `espressif/mdns`, whose version and checksum are in `dependencies.lock`. For Python packages
ESP-IDF names only ranges; the exact set of the released images is in `tools/python-packages.txt`, with the command to install it.

The second command needs access to `files.pythonhosted.org`.

### What is not in the repository

Git holds only what cannot be recreated. Everything else is downloaded or built, in the version named here:

| What | Version named in | How to get it |
|---|---|---|
| ESP-IDF with compiler, CMake and Ninja | this chapter: v6.1.1 | the commands above, about 5 GB |
| Python packages | `tools/python-packages.txt` | the command at its top |
| `espressif/mdns` | `firmware/idf_component.yml`, `dependencies.lock` | fetched by the first build |
| `espressif/esp_tinyusb` 3.0.1, including TinyUSB | `firmware/idf_component.yml`, `dependencies.lock` | fetched from the Espressif Component Registry by the first build |
| MP3 encoder, optional | `firmware/mp3_encoder.pin` | [the MP3 chapter](#optional-smaller-audio-files-with-mp3) |
| Firmware images, `build-*/` | | `tools/build.sh release`, `dev` or `selftest` |
| Simulator and test programs, `build-host/` | | `tools/sim.sh`, `tools/validate.py test` |
| The app Ideas for the Mac | needs macOS 26; last built with Xcode 27.3 | open `Apps/Ideas/Ideas.xcodeproj`; no packages |

`build-*/`, `managed_components/` and `out/` can be deleted at any time. A new build makes them again.

A few generated files are kept in Git on purpose:

| File | Made by | Why it is kept |
|---|---|---|
| `core/font/faces.cpp`, `core/font/japanese.cpp` | `python3 tools/bake_fonts.py` from the fonts in [SOURCES.md](../core/font/SOURCES.md) | A build then needs neither the font files nor FreeType, and other FreeType versions move single pixels |
| `third_party/` | copied from the sources in its [README](../third_party/README.md) | Host and device compile the same copy, so the tests run the shipped code |
| `docs/images/` and `Apps/Ideas/AppIcon.png`, at the top of the repository | the simulator and the icon tool; `device.jpg` is a photo; `ideas.png` and `device-view.png` show the app with invented notes | The README shows them |
| `Device/Case/recorder-case.3mf` and `parts.png` | `Device/Case/build.sh` with OpenSCAD 2026.10.11, laid out in Bambu Studio 02.09.02.65 | Printing the case then needs no OpenSCAD |
| On the branch `website`: `docs/model/case.bin` | `python3 Showcase/case_model.py` with numpy 2.0.2, from `Device/Case/recorder-case.3mf` | GitHub Pages serves the simulator from Git and builds nothing |
| On the branch `website`: `docs/fonts/*.woff2` | fonttools 4.60.1 with brotli 1.1.0 (`pyftsubset`), from google/fonts, commit d50d12f1, reduced to the characters the page needs | The same |
| On the branch `website`: `docs/teaser.jpg` | `node Showcase/teaser.mjs` | Social networks show it with a link to the simulator |

## 3. Build

In the folder of this file's parent (the one with `version.txt`):

```bash
tools/build.sh release
```

The last lines name every version and check the size. The image is `build-release/recorder.bin`. For the checks after the
first installation there are two more images, a self-test and a development image:

```bash
tools/build.sh selftest
```

```bash
tools/build.sh dev
```

The development image has commands that press buttons and show the screen to a computer over USB, and it says so on its
screen. Use the release image in daily life.

## 4. Install

[DEPLOY.md](DEPLOY.md) leads through it, with one command per step: check the board, make a backup, test the parts, install,
verify. It refuses to go on after an error, and `tools/deploy.py restore` brings the old content back.

## 5. First run

1. Without a card the screen says **Insert SD card**. Put it in; the list appears without a restart.
2. Set up the app and a network, before the first recording if you can: hold both buttons for 3 seconds. This is **Connect**.
   With the Recorder awake on your Mac's USB cable, you can click **Connect…** in Ideas instead; no button is needed.
   Open Ideas nearby, accept the pairing request, choose a network in the app and enter its password. The Recorder gets the
   date and time from the network. Without them a note shows its number and length instead of a date.
3. **Record** is focused. Press Select and speak, press again to stop. Or hold Select and let go when done.
4. Optional: enter an API key in the app. When you leave Connect, the Recorder asks whether it may send recordings to the
   provider. Nothing is sent before you say yes.

## 6. Buttons

There are two: **Select** and **Switch**. Hold the Recorder so that you can read it: Select is the upper one and Switch the lower one.
A new Recorder shows its picture turned by 180 degrees (*Settings → Layout → Orientation*: Down), so the board stands on its head. You can
turn the picture; the roles then follow it, and the hints on the screen show which button is which.

| | Press | Press twice | Hold |
|---|---|---|---|
| **Select** | Open, do, next page | Start a hands-free recording, from nearly everywhere | Record while held |
| **Switch** | Next row | **Previous row** | Settings, or back Home |
| **Both** | A picture of the screen, kept on the card | | 3 seconds: Connect |

The two double-taps are shown nowhere on the device:

- **Switch twice goes one row back.** From *Record* it leads to *Settings*, the last row.
- **In the radio, Switch twice changes the station**; a single press changes the volume, Select leaves.

Also good to know:

- **While recording**, press Switch to mark a Moment. To stop, press Select in hands-free mode or release Select in hold-to-record mode.
- **In a note**, Switch opens its menu: play, transcribe, details, delete.
- **After Delete** you have 2 seconds: Select brings the note back, Switch deletes at once.
- **Asleep**, press the button called PWR on the board to wake it: Select on a new Recorder, Switch if you chose Portrait. This press does nothing else.
- A recording under 2 seconds, or without any sound, is thrown away. The longest is 60 minutes.

## 7. Pairing, networks and time

**USB Disk.** Connect a USB data cable, open **Connect** in Settings, and press Switch while the bottom line shows a pill (the Switch button) with **USB Disk**. The Recorder restarts and gives the computer exclusive, writable access to the entire SD card. Recording and sync stop, and the USB console is unavailable in this mode. Changes to the disk can remove or damage notes. Eject the disk on the computer, then hold the lower button for a second and let go to restart normally. The USB Disk screen keeps the Recorder's orientation. USB Disk is off after an ordinary restart.

**Demo.** To film the Recorder without showing your notes, turn on **Demo** in Settings → Privacy. Home then shows eight invented notes: some processed, with titles, topics and categories, and some without any processing. Nothing on the card changes. Recordings made in Demo play back, are not added to your notes, and are not synced or processed. Reset is refused while Demo is on. Demo stays on, as you left it, until you switch it off: through sleep, so sleeping and waking can be filmed too, and through a restart. Deleted notes stay deleted, and recordings stay, the newest one with its sound. They are kept in two private files on the card. Turn Demo off, and your own notes are back; the next Demo starts fresh.

- **A new phone or computer can pair only while Connect is open.** Devices that were paired before sync at any time.
- **On a Mac's USB cable**, Ideas can open Connect for you. It closes when setup is done, after 5 minutes, or when you press
  Select. Pairing itself still runs over Bluetooth.
- If pairing fails, remove the old "Ideas Recorder" in the Bluetooth settings of the phone or Mac and try again.
- The Recorder remembers 5 networks and uses the 2.4 GHz band only.
- **Date and time** come from the internet (pool.ntp.org) while a network is connected, and are kept by a small clock on the
  board while there is power. **The time zone** comes from Ideas at each Bluetooth connection; until then times are UTC and
  marked as such. Setting the language needs a later version of Ideas.
- **Any device in the same network can read your notes** while the Recorder is awake, see chapter 9. In
  *Settings → Privacy → Wi-Fi sync* you can turn this off. Syncing then goes over Bluetooth only, which is
  slower and, with a standard build, needs a newer app than today's (see the chapter about MP3).

## 8. Online processing

With your own key and your consent, the Recorder sends recordings to OpenAI for transcription, and the text for title and
insights. You pay for it, at the provider's prices. Before the question you see what is sent, to whom, and how many notes are
waiting. **Yes** includes the waiting ones and all later ones. *Settings → Privacy → Processing* changes your answer.

The radio connects to the four stations in its list: Deutschlandfunk, Deutschlandfunk Kultur, Deutschlandfunk Nova and FM4.

## 9. What others can see: known weaknesses

| | Weakness | What you can do |
|---|---|---|
| W-1 | **Wi-Fi access has no password and is not encrypted.** Anyone in the same network can read every note and change networks, key and radio station while the Recorder is awake. | Turn off Wi-Fi sync in networks you do not trust, such as hotels and cafés. |
| W-2 | A key that today's app sends **over Wi-Fi** crosses the network unencrypted. A newer app can use Bluetooth. | Enter the key only in a network you trust. |
| W-3 | **Pairing needs no code.** Someone nearby could pair while Connect is open. Any program on a computer the Recorder is plugged into can open Connect too. | Open Connect only when you need it, and leave it when done. Plug the Recorder only into computers you trust. |
| W-4 | **Key and network passwords are not encrypted in the flash.** Someone who holds the device can read them out. | Use a key of its own with a spending limit, and revoke it if you lose the device. |
| W-5 | **The card is not encrypted.** Any card reader shows the recordings and texts. | Keep it like a notebook. |
| W-6 | The Recorder announces itself under a name with a number that stays the same until a reset. | Reset gives it a new one. |

W-4 could be closed with flash encryption, but that writes a lock into the chip that cannot be undone, and would keep you
from installing another firmware or restoring a backup. So it is left out on purpose.

## 10. Remove credentials, reset, give away

- **A network or the key:** in the settings of the Recorder in the Ideas app.
- **Everything:** *Settings → Privacy → Reset*. It asks first, and again whether the data on the card shall go too. Networks,
  key, pairings, consent and all choices are erased. It works without network and card.
- **Erased notes can be recovered** with special programs until the space is written again. This holds for Delete, Delete all
  and Reset, as for any memory card. Before you give the card away, overwrite it completely on a computer, or keep it.
- Remove "Ideas Recorder" from the Bluetooth settings of your phone and Mac, and revoke the key at the provider if the device
  is lost.

## 11. Coming from the earlier firmware

Nothing carries over. Keep this order:

1. Sync with Ideas over Wi-Fi, and check in the app that the audio of the notes you want to keep has arrived.
2. Take the card out and keep it as a backup.
3. Install this firmware. The first installation erases the old settings ([DEPLOY.md](DEPLOY.md)).
4. Insert another, empty card. On a card with old notes the Recorder changes nothing and asks for a different one.
5. **Pair and set up Wi-Fi before the first recording**, so that the clock is right: numbers start again at 1, and the app
   tells a new note from an old one with the same number by its time.

## Optional: smaller audio files with MP3

The standard build contains no MP3 encoder, does not download one and does not need one.

**1. Decide.** With an encoder every recording also gets an MP3 copy of about a quarter of the size, so sync and upload are
faster. Without it everything works with the original recordings. One difference: today's Ideas app asks for
MP3 **over Bluetooth**, so from a standard build it receives no notes that way, not even their texts. Over Wi-Fi it takes the
original. A newer app will not need the MP3.

**2. License.** An encoder keeps its own license, and this project keeps the PolyForm Noncommercial License. If you only use
the image yourself, you usually have little to do. If you pass on an image that contains both, you must follow both. An encoder
under the LGPL can ask for notices, its source code and a way to exchange the library; one under the GPL does not go together
with a noncommercial rule at all. The simple way: pass on the standard image, and let others add an encoder themselves. Read
the license texts; this guide is no legal advice.

**3. Fetch.** No encoder has been tried on the board yet, so none is recommended here. The build accepts exactly one, whose
name and version stand in `firmware/mp3_encoder.pin`; at present that is a stand-in of this project that writes silence. To
use a real one: take it from its official source in a fixed version, check its checksum, and put into `external/mp3_encoder`

- `encoder.txt`: one line with name and version, the same line as in `firmware/mp3_encoder.pin`,
- the encoder's `.c`, `.cpp` and `.h` files,
- one small file that implements `encodeMp3()` of `platform/mp3_encoder.h`. The stand-in is an example.

Git ignores this folder. To try the chapter with the stand-in:

```bash
mkdir -p external/mp3_encoder && cp tests/fixtures/mp3_encoder/* external/mp3_encoder/
```

**4. Turn on.** The setting is `CONFIG_RECORDER_MP3`; this command sets it:

```bash
tools/build.sh release mp3
```

The image is in `build-release-mp3`. If the encoder is missing or has another version, the build stops and names this chapter.

**5. Check.** First on the computer: this encodes a generated tone, decodes it and compares. It must say `ok`; the stand-in
writes silence, so with it `the copy is silent` is right.

```bash
tools/mp3/tone.sh
```

The output of the build contains the line `MP3 encoder:` with name and version, and so does
`build-release-mp3/versions.json`. (The release image itself says nothing over USB; a development image names the encoder in
its first line.) Then, on the Recorder, record half a minute of a steady tone. The copy must be there within half a
minute after the recording ends, and play on the Mac; recording, buttons and sync must work as before.

**6. Remove.** Delete `external/mp3_encoder` and build with `tools/build.sh release`. Copies on the card stay, can still be
synced, and are deleted with their note. Nothing on the card has to be converted.

## 13. Simulator and tests

The same program runs in a window on a Mac, with two buttons and invented notes. It opens no network to the outside.

```bash
tools/sim.sh
```

All tests, in about a minute:

```bash
tools/validate.py test
```

[VALIDATE.md](VALIDATE.md) lists every other check, [PORTING.md](PORTING.md) what another board needs, and
[ARCHITECTURE.md](ARCHITECTURE.md) how the parts fit together. Licenses: [NOTICES.md](../NOTICES.md).
