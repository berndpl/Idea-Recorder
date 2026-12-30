# Validate

What proves what, with one command each. Chapter 1 runs on a computer alone and proves the logic. Chapters 2 to 4 need a
Recorder. Limits and evidence are in [RUBRIC.md](RUBRIC.md); what covers which requirement is in [TEST-MAP.md](TEST-MAP.md).

1. [On the computer](#1-on-the-computer)
2. [On a Recorder, automatic](#2-on-a-recorder-automatic)
3. [On a Recorder, by a person: one hour](#3-on-a-recorder-by-a-person-one-hour)
4. [What takes longer](#4-what-takes-longer)
5. [Where each device item is checked](#5-where-each-device-item-is-checked)

## 1. On the computer

Get the tools first ([GUIDE.md](GUIDE.md), chapter 2). Every command ends with exit code 0 only if all of it passed, and
keeps its output in `out/validation/<commit>/`. None opens a serial port or needs a network. Times are from an Apple M-series Mac.

| Entry point | Command | Time |
|---|---|---|
| TEST | `tools/validate.py test` | 1 min |
| BUILD-DEV | `tools/validate.py build-dev` | 2 min |
| BUILD-REL | `tools/validate.py build-release` | 2 min |
| SIM | `tools/sim.sh` | open until you close it |
| SCRIPT | `build-host/captures out/mine my-scenes.txt` | seconds |
| JOURNEYS | `tools/validate.py journeys` | 1 min |
| CAPTURE | `tools/validate.py capture` | 2 min |
| COMPARE | `tools/validate.py compare` | seconds; needs the private folder `.local/References/` |
| FAULTS | `tools/validate.py faults` | 1 min |
| CONTRACT | `tools/validate.py contract` | 20 s |
| ONLINE | `tools/validate.py online` | 30 s |
| BUDGET | `tools/validate.py budget` | 20 s |
| SOAK | `tools/validate.py soak` | 6 min |
| BENCH-SIM | `tools/validate.py bench-sim` | minutes; needs the private `bench.py` |
| SCAN | `tools/validate.py scan` | 10 s |
| DEPLOY | `tools/validate.py build-dev build-release build-selftest deploy`: it installs these three images on a pretend board | 5 min, first build 10 more |

More: `build-selftest`, `device-tools` (the checks of chapter 2 against the simulator), `busy` (recording under load with the race checker), `fuzz`, `mutate`, `drivers` and `alarms` (do the tests
notice errors?), `mp3` (the switch for an encoder). `tools/validate.py list` explains all, `tools/validate.py all` runs all
that need no private file.

**A scene file of your own** has blocks of a header and one command per line:

```text
[my-scene] setup=D notes=L how=check
on
select
wait 3000
expect recording 1
shot while-recording
```

`setup` is `D` (plain: the first choice of every row in Settings) or the owner's `O`; `notes` is `L` (26 invented notes) or a number. `how=check` compares nothing
but `expect`. All commands: start `tools/sim.sh` and enter `help` in the terminal it names, or read `tools/sim/script.cpp`.

## 2. On a Recorder, automatic

[DEPLOY.md](DEPLOY.md) comes first. With the development image installed. **With notes on the card** A runs only what writes nothing there
(start, restarts, memory, notes still there; about 2 minutes); everything else in this table needs an empty card.

Run these in a terminal. A script or an assistant must add `--real`, so that it cannot reach a Recorder by mistake.

| | Command | What it proves | Time |
|---|---|---|---|
| A | `tools/deploy.py verify` | The short check, when wanted: as A+ with 5 restarts and 5 kinds of presses, without sleep. Says `LONG CHECK ADVISED` when parts changed that only A+ covers: board, platform, start, sleep, build settings | 5 min |
| A+ | `tools/deploy.py verify --full` | Start, 20 restarts, memory, screens as in the simulator, press times against the old firmware, a recording without gaps, empty battery, broken screen, Wi-Fi, sleep | 40 min |
| B | `tools/deploy.py verify --only gestures` | About 150 scenes of the gesture table and the journeys, press by press | 25 min |
| C | `tools/deploy.py verify --only bluetooth` | The strict client over real Bluetooth. Stay there: macOS asks once for Bluetooth and once to pair | 3 min |
| D | `tools/deploy.py verify --only standin` | Transcription with a pretend provider on your computer: the question, nothing sent before Yes, the text arrives. Needs Wi-Fi, and macOS may ask to allow incoming connections | 3 min |
| E | `tools/deploy.py verify --only endurance` | 8 hours of use: no crash, no restart, no shrinking memory. `HOURS=1` before the command shortens it | 8 h |

- Each writes a report into `out/device/`. **CANNOT is not PASS.**
- **Performance over time:** A also adds one line to `docs/performance.jsonl` (press times, memory, image size, transfer speed; no
  note content) and says `SLOWER OR LARGER` when a value is noticeably worse than in the last good checks. Commit that file. The page
  is `out/performance.html`; `tools/performance.py` writes it again at any time. A rehearsal keeps its own history.
- **Without a Recorder:** `performance/scenarios.json` names estimates from the simulator (presses, start, card reads) for the general
  performance-check tool; `performance/bench/simulator.sh` prints them. They are never mixed with measured times.
- **Wi-Fi** needs a test network. Write these two lines into `.local/test.env` in this project (the folder with `version.txt`); Git ignores it:

```text
TEST_WIFI_SSID=name of a 2.4 GHz network
TEST_WIFI_PASSWORD=its password
```

- The development image is called **RecDev**, so that Ideas does not take it for your Recorder. Quit Ideas
  anyway during the checks. Remove RecDev from the Mac's Bluetooth settings when you are done.
- To try any of this without a Recorder, add `--rehearse ~/recorder-rehearsal`.

## 3. On a Recorder, by a person: one hour

With the **release** image. Everything a computer can check has passed before. The order saves card changes. Note what
differs; a photo helps. You need: the Recorder, two cards of different brands, one of them with 32 GB, a computer with a card
reader, your iPhone and Mac with Ideas, a key of the provider.

**A. First start, no network (10 min)**

| | Do | Right if |
|---|---|---|
| 1 | Start without a card, then put an empty card in | `Insert SD card`, then the empty list without a restart |
| 2 | Press Select, speak for 10 s, press Select | `Saved`, a row with 10 s. No click or thump at its start |
| 3 | Hold Select, speak, press Switch twice, let go | The row shows two Moments |
| 4 | Open the first note, Switch, Play | Your voice, clear, not distorted, right speed |
| 5 | Delete it, press Select within 2 s; delete again, wait | It returns; then it is gone |
| 6 | Settings: volume, sound theme, key sounds | Each sound whole, also the first after 2 minutes of quiet. Compare with the old firmware by ear |
| 7 | Press Switch 24 times, then hold it | Each press moves one row. Then no trace of old text on the screen |
| 8 | Settings, Orientation: each of the three. A new Recorder starts with Down. Try 7 presses in each | The upper or outer button is Select, as the picture says |

**B. Sleep and battery (10 min, no cable)**

| | Do | Right if |
|---|---|---|
| 9 | Wait 1 minute | The sleep picture, complete and dark enough |
| 10 | Press **PWR** (the lower button of the board, the upper one in Down), then let it sleep and wake it again, 5 times | Home each time, nothing else happens. If it never wakes: disconnect the battery for 10 s, and note it |
| 11 | Press a button while the sleep picture is being drawn | Back Home |
| 12 | Leave it alone over night | In the morning the same picture, and it still wakes |
| 13 | Connect the charger | The charging sign appears within a minute |

**C. Card and power cuts (15 min)**

| | Do | Right if |
|---|---|---|
| 14 | Pull the card in the list, while playing, while recording. Put it back each time | It says what happened, goes on, and keeps what was recorded |
| 15 | Record, and disconnect the battery after 20 s. Repeat 3 times, once while a note is deleted | After the start the note is there, with at most the last 5 s missing. All others are there |
| 16 | Fill the card on the computer until 5 MB are free, then record | It refuses with `Storage full`. Notes still play |
| 17 | Format a card as exFAT, put it in | It asks for another card and changes nothing |
| 18 | The other card brand, and the 32 GB card: steps 2, 4, 5 | As before |
| 19 | Your old card (it is only read, but keep a copy) | `Use another card`. The files are unchanged on the computer |

**D. Ideas, network and online (20 min)**

| | Do | Right if |
|---|---|---|
| 20 | Hold both buttons for 3 s | `Connect`. Does the page look right to you (question Q24 of the spec)? |
| 21 | iPhone: pair, choose the network, first with a wrong password | `Problem`, then it joins without leaving Connect |
| 22 | Mac: pair in Connect; then again outside of Connect from a device that is new | The first works, the second is refused |
| 22a | Mac: remove the pairing on both sides, plug the awake Recorder in, click **Connect…** in Ideas | Connect opens without a button and without a restart, and the Mac pairs. After closing the window in Ideas, Connect closes. Plugging in alone opens nothing |
| 23 | Sync on both | All notes with date, text and sound, none twice. Delete one in the app: it goes on the Recorder too |
| 24 | Enter the key in Ideas, leave Connect | The question appears on the Recorder. **Before** `Yes` nothing is sent |
| 25 | Yes, record a minute of speech | Text, title and insights within a few minutes |
| 26 | Radio: each station, Switch for volume, twice for the next | Music without gaps for 2 minutes each |
| 27 | Settings, Privacy, Wi-Fi sync off | Ideas no longer finds it over Wi-Fi |

**E. Last (5 min)**

| | Do | Right if |
|---|---|---|
| 28 | Open `out/gallery/index.html` and go through the listed differences to the old screens | You accept each, or note it |
| 29 | Settings, Privacy, Reset, keep the card's data | It asks, restarts, and has no network, key or pairing. The notes are there |

A comparable board (spec 7.2) needs A and B in its own orientation, C without 18, and D with one Apple device. Until then it is
**untested**, whatever the simulator says.

## 4. What takes longer

| What | How | Good if |
|---|---|---|
| Sleep current, battery life (R-PWR-7) | A power meter in the battery line: asleep, idle, recording. Or: charge fully, make 10 notes a day, count the days | Not worse than the old firmware |
| Safe level (Q15, R-REC-11) | Let the battery run down to about 5 %, record 5 times | Each ends by itself, is complete, and shows `Charge now`. If it dies first, raise `kSafeRecordingMillivolts` in `core/power/battery.h` |
| 20 wakes without a cable (R-PWR-8) | Over night, on battery | The battery history has no gap in the morning |
| 60 minutes of recording (R-REC-5) | Start hands-free, leave it | It stops by itself and is complete |
| 20 power cuts in a recording, 20 pairings (R-REC-8, R-APP-16) | As steps 15, 21 and 22 | All |
| Network capture for a day (R-PRV-1) | On a router that logs, with online processing off | No contact with the provider |
| Start time by video (P-24, R-REC-3) | Film power on, and 20 presses with a sound right after them | Home within 4.7 s; aim: sound from 0.5 s after the press |
| Old and extended Ideas app (R-APP-14, R-IDE) | When the extended app exists | - |

## 5. Where each device item is checked

"A" to "E" are the commands of chapter 2, numbers the steps of chapter 3. Items of the pure software gates (S1, S2, Q, S4-04 to S4-12) are repeated with the commands of chapter 1.

| Items | Where |
|---|---|
| S1-01, S1-02, S1-03, S1-04, S1-05, S1-06, S1-07, S1-08, S1-09, S1-10, S1-11, S2-01, S2-02, S2-03, S2-04, S2-05, S4-04, S4-05, S4-06, S4-07, S4-08, S4-09, S4-10, S4-11, S4-12, Q-01, Q-03, Q-04, Q-07, G8-01 | chapter 1, on the commit that is installed |
| R-UI-1 | B; by hand: any 20 cells of the table in spec 3.3 during steps 2 to 8 |
| R-UI-2 | B, and `button edges` in the start report; steps 2 and 3 |
| R-UI-3, R-UI-4 | B (scenes `AC-UI-3`, `AC-UI-4`); step 7 |
| R-UI-5 | B (`AC-UI-5`); step 2, from a note row, filmed |
| R-UI-6, R-BTN-10, R-PWR-4 | steps 8, 10, 11 |
| R-UI-7 | B (`AC-UI-7`, `undo-…`); step 5 |
| R-UI-8 | B (`…--both-short`); C reads one back over Wi-Fi in A |
| R-UI-9 | B (`…--both-3s`); step 20 |
| R-UI-10 | step 7 |
| R-BTN-6 | A (`presses`); step 6 |
| R-BTN-8, R-SEC29, R-PRV-2, R-PRV-3, R-ONL-1, R-ONL-3, R-ONL-4, R-ONL-5, R-ONL-6, R-ONL-7, R-ONL-8 | D; with the real services: steps 25 and 26 |
| R-BTN-9, R-ST-1 | B |
| S4-01, S4-02, S4-03, S4-13 | A (`screens`) for 6 views; other screens: step 28 and what steps 1 to 29 show |
| R-MSG-1, R-MSG-2 | B; steps 14 to 18, 21 |
| R-REC-1, G4-02 | A (`recording`, `transfer`), while the screen refreshes; repeat with Ideas syncing at step 23 |
| R-REC-2, R-REC-3 | step 2 and chapter 4 (video) |
| R-REC-4, R-REC-5 | step 2 with 1 s; chapter 4 (60 minutes) |
| R-REC-7, R-STO-2 | steps 16 and 17 |
| R-REC-8, R-REC-9, R-REC-12 | step 15; chapter 4 |
| R-REC-10, R-STO-3 | step 14 |
| R-REC-11 | chapter 4 (safe level) |
| R-REC-13, R-STO-1, R-STO-4, R-DEL-2, R-PLY-1 | steps 4, 5 and 23 |
| R-REC-14, R-APP-5, S8-13 | only with a real encoder: GUIDE.md, chapter about MP3 |
| R-STO-5 | a card with 500 invented notes, made with `recorder_sim --notes 500 --card file` and copied to a card; times as in A |
| R-STO-6, R-APP-13 | step 19; then Ideas with a copy of its library |
| R-DEL-5 | A (`clean`) |
| R-SND-2, R-SND-3 | step 6 |
| R-PWR-1, R-PWR-2 | A (`sleep`); step 9 |
| R-PWR-3 | A (`sleep`); step 10 |
| R-PWR-5 | A (`low_battery`); chapter 4 |
| R-PWR-6 | A (`restarts`); step 20, then `tools/deploy.py check` in Connect: it restarts the Recorder |
| R-PWR-7, R-PWR-8 | chapter 4 |
| R-PWR-9 | A (`dead_screen`) |
| R-PWR-10, R-PWR-11 | steps 12 and 13 |
| R-TIM-1, R-SET-8 | A (`notes` sets the clock); step 23 |
| R-DEV-1 | A (`start`, `sleep`) |
| R-DEV-2 | A without a crash is the good case. The bad one: send `CRASH` three times within a minute with a serial monitor; the light blinks slowly, and `tools/deploy.py install dev` still works |
| R-DEV-3 | C finds RecDev; Ideas does not list it |
| P-17 | A (`restarts`) |
| P-18, P-19, P-20 | A (`transfer`), at three times of day |
| P-21, P-22, P-23 | A (`memory`) |
| P-24, P-26 | chapter 4 (video) |
| P-25 | B (`AC-UI-3`) |
| P-32, G6-01 | A (`presses`); with `--boot` 5 times: `.local/References/Performance/bench.py --boot` |
| S6-01, G7-01 | A (`contract`), C; then steps 21 to 23 |
| R-APP-1, R-HTTP, R-X-MODEL, R-READ-9, R-APP-4 | A (`contract`); step 23 |
| R-DISC | C finds it by name and number; `dns-sd -B _recdev._tcp` with the development image |
| R-WRITE, R-APP-9, R-SET-1, R-SET-2, R-CON-2, R-NET | steps 21, 24, 26 |
| R-APP-2, R-APP-15, R-APP-17, R-SET-3, R-SET-6 | C |
| R-APP-3, R-APP-6, R-APP-7, R-APP-8, R-APP-18 | C; steps 21 to 23. For the lost link, carry the phone out of range during a sync |
| R-APP-10 | step 23, before the key |
| R-APP-11 | step 29, then 21 again |
| R-APP-12 | press buttons and record during step 23 |
| R-APP-14, R-IDE, R-SET-7 | chapter 4 (extended app) |
| R-APP-16 | chapter 4 (20 pairings) |
| R-SET-5 | open the Recorder's address in a browser; `nmap` of that address shows only port 80 |
| R-SET-9, R-PRV-1 | chapter 4 (network capture) |
| R-CON-3 | B (`AC-CON-3-opening`); step 20, left at once |
| R-CON-4, R-CON-6 | steps 20 to 22 |
| R-CON-5 | `tools/deploy.py check` during step 21, up to 20 times: each restarts the Recorder |
| R-LOC-1, R-LOC-2 | steps 22 and 27 |
| R-PRV-7, R-PRV-8 | steps 24 and 25, then a restart with `tools/deploy.py check` |
| R-PRV-4, R-PRV-5 | step 29, then `tools/deploy.py backup` and a search of that file for the network's name |
| R-PRV-6 | the log of the release image: `tools/deploy.py verify` keeps none; read with any serial monitor during steps 20 to 25 |
| R-OFF-1, G4-01 | A without a network file; steps 1 to 8 |
| R-OFF-2 | step 26 before step 20 |
| R-OFF-3 | step 23, then switch the router off and do step 2 |
| R-BOOT-1, R-BOOT-2, R-BOOT-3 | steps 1 to 5 |
| R-BOOT-4 | cannot be made on a good board; the start report of A lists memory |
| S8-09 | watch the clock in steps 1 to 3 of DEPLOY.md |
| S8-12 | someone else, with GUIDE.md alone |
| G3-01 | A (`restarts`), development image; release image: `tools/deploy.py check` 20 times, Home each time |
| G3-02 | E; release image: 8 hours beside you |
| G8-02 | chapter 3 |
| G8-03 | DEPLOY.md, step 4; `tools/deploy.py restore` on a second evening, then steps 3 and 4 again |
| P-01 to P-16 | A (`presses`) |
| Screens SCR-1 to SCR-18 | A (`screens`), steps 1 to 29 |
