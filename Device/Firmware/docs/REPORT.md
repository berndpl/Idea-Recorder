# Report

## Phase 2 so far: on the owner's Recorder, 2026-12-24 and 25

The kit was followed on one real board: check, backup, self-test, development image, full check, release image. The backup was
read twice with the same result. All 12 parts passed the self-test. The last full check ran on commit `e529222`: 14 checks passed,
none failed, 3 could not run.

| Seen on the board | Result |
|---|---|
| Restarts | 20 of 20 in the check; 214 of 214 in a separate test after the USB fix |
| Press times, 16 kinds, 10 times each | None slower than the old firmware. From button to finished screen (median): 665 to 1,065 ms, before 682 to 6,291 ms |
| Free internal memory, without Wi-Fi or Bluetooth in use | 184,311 bytes, lowest 151,300 |
| Screens | 6 views as in the simulator; of the topic drawing only the header was compared |
| Recording, empty battery, broken screen | Saved, noticed, saved |
| Sleep, development image | Sleeps by itself, back by its timer after 104 s |

Part of the gain in the times seen from the Mac comes from a faster console (50 ms for a picture, before 126). The times in the
table are the Recorder's own and do not contain it.

**Faults that only the board showed, all fixed:** creating test notes overflowed a stack; a healthy sound chip was reported as
silent; USB hung after about one in 35 restarts (the clock was set up twice, see `sdkconfig.defaults`); messages of two tasks
were mixed on USB; the development image did not answer after a timer wake; the kit expected another name for the chip; the check
measured presses with the wrong layout and text size.

**Not tried on the board yet:** Wi-Fi, transfer and the exchange with the Ideas app, Bluetooth beyond being visible, transcription
and radio, gaps in a recording, gestures (`verify --only gestures`), waking the release image with the lower button, running on
battery, sleep current and battery life, `restore`.

# Report of phase 1

Written before a board was available. Where it says that something was never tried on a board, the part above is newer.

In phase 1 no serial port was opened, no device flashed, nothing published. (A USB device was plugged in at times and left alone.) Everything
below was tested on a Mac, mostly in the simulator, which runs the same application code as the firmware.

## What failed or stays open

1. **Gate S7 does not hold to the letter:** three board facts have no real second source. None of them can damage the board as far
   as the documents say; only the first start shows whether they are right.
2. **No gate says anything about the real board.** See [What phase 1 cannot prove](#what-phase-1-cannot-prove).
3. **Start time: aim missed.** Estimated 3.6 s from restart to Home. The limit of 4.7 s holds, the aim of 3.0 s does not.
   About 1 s of the estimate is an assumption for the real parts.
4. **Today's Ideas app gets nothing over Bluetooth alone** from a standard build: it asks for MP3 there, and the build has
   no encoder on purpose. Over Wi-Fi it gets everything. A newer app will not need the MP3.
5. **No real MP3 encoder was tried.** The switch works with a stand-in that writes silence.
6. **The real Bluetooth check was only compiled,** never run: it would have used the Mac's radio.
7. **The recognition of a card with old notes is a guess** from the app's side. Keep the old card out until step 19 of
   [VALIDATE.md](VALIDATE.md), and copy it first.
8. **The first install by GUIDE.md was not tried** as it is written: here the Python packages came from Espressif's own server.

## Gates

Phase 1 only: on this Mac, with a simulated board. Four agents that wrote none of the code judged the whole rubric on commit
`4fc6cfe`, each from its own clean copy. Their findings were fixed, and a fifth agent checked those points again on `0bc5251`.
What it found was fixed too, and a sixth agent reviewed
those last changes on `6b44d28`. It found that `verify` could miss a silent part or a cut picture on a real board. That is fixed
and tested, without yet another review. Tests, scan, the three
builds, the driver mistakes and the rehearsals ran on the final code. All other checks ran on `1ac2b64` or, for the long run, the
memory mistakes and the clean copy, on `2ccf3ef`. Since then the firmware changed in one unused constant and one waiting time
(the amplifier's, from 80 to 100 ms), which the simulator does not use.

| Gate | Result | Not covered |
|---|---|---|
| S1 Real firmware builds | **Holds.** A clean copy gives the same images bit for bit, without warnings from this project | The package download as GUIDE.md describes it |
| S2 Tested logic | **Holds.** [TEST-MAP.md](TEST-MAP.md) names the test for each criterion | - |
| S3 Complete simulator | **Holds** (simulated) | - |
| S4 All screens | **Holds** (simulated). In all 49 reference states boxes, symbols and lines start within 1 pixel wherever both pictures show the same thing. In 16 of them the content differs, so that lines cannot be paired: other notes, another curve or drawing, another number of status symbols. On purpose: "Style", which the old firmware left out, and the Undo arrow after deleting | Your look at the gallery; no picture of the words Reconnecting, Busy and Wi-Fi error |
| S5 Survives faults | **Holds** (simulated) | A very slow card loses sound, see "Known gaps" |
| S6 Contract | **Holds** (simulated) | The real Ideas app; a false certificate; packets of 23 bytes for long recordings |
| S7 Hardware layer reviewed | **Not fully.** Order of commands, timing and review hold. But by the letter of the rubric three facts lack a real second source, after searches in vendor documents and code, an independent firmware, the old firmware and the web: pins 45 and 3 at the start, the charge signal, the exact battery reading | Everything on a real board |
| S8 Deployment kit | **Holds** (rehearsed with a pretend board) | Flashing itself; the Bluetooth check |

Evidence: `out/validation/`, one folder for each commit, on this Mac only.

## Results on the final code

| Check | Result |
|---|---|
| All tests, with memory and undefined-behavior checks | 345 tests, 90 deployment scenarios, the contract and online clients: passed in 51 s |
| Do the tests notice errors? | 58 limits changed one at a time, 3 memory errors and 23 driver mistakes planted: all noticed |
| Screens | 1,194 scenes, 664 pictures; 49 of 49 reference states compared |
| Journeys and gesture table | 387 scenes, none failed |
| Power cuts and card faults | 157,394 states, no lost or damaged note |
| Random input | 2.6 million rounds, nothing found |
| Recording under load, with the race checker | 1.5 million samples while the card paused, the screen refreshed and notes were sent: none missing |
| Long use | 7 simulated days with sleep and 27 hours without: memory constant |
| Deployment rehearsal | All 7 steps passed |
| Clean clone | Both images are bit for bit the same as those here |
| Scan for secrets, personal data, encoders | No secret and no encoder |

The long run found a real flaw on the way: a kept list page changed its size in memory with its content. It is fixed.
Independent agents found about 50 more flaws in the finished code. All were fixed or decided by the owner.

## Sizes and speed

| | Value | Limit |
|---|---|---|
| Release image | 1,517,680 bytes | 2,890,816 |
| Development image | 1,660,272 bytes | 2,890,816 |
| Fixed internal memory, release | 46,640 bytes | 126,900 |
| Free internal memory with everything on (estimate) | 102,900, lowest 77,900 | 38,960, lowest 22,028 |
| 16 kinds of presses with 10, 100 and 1000 notes (estimate) | 0.65 to 1.03 s | all within the old firmware's times |
| From a restart to Home (estimate; 1 s of it is assumed) | 3.64 s | 4.70 |
| Note list over the network, first byte (estimate) | 72 ms | 100 |

## What is proven, and what only simulated

- **Proven on this Mac:** the logic, the file format after power cuts, the exact bytes to the app, the pictures, that the
  image builds, fits and is the same each time, that the deployment tool stops at every fault we could think of.
- **Only simulated or estimated:** all times, memory while running, everything that touches a part of the board. The drivers
  were tested against models written from data sheets. A mistake in both would not show.

### What phase 1 cannot prove

The drivers on the real board; sound and picture quality; real press times; real Bluetooth and Wi-Fi; sleep current and
battery life; timing under load; the real Ideas app.

### Known gaps

- **Sleep current:** pull-up resistors may keep feeding the sound chip in sleep. Only a measurement shows it.
- **Weakly confirmed board facts,** each a risk at the first start: how long the sound supply needs before the clock chip
  answers (one source says 5 ms, we wait 20); that the battery reads about 2 % low (one board; the chip's sheet allows that much); that pins 45 and 3 are safe at the start
  (circuit diagram and chip sheet); that the charge signal only drives the red light. [HARDWARE-FACTS.md](HARDWARE-FACTS.md), section 21, has the full list. The self-test covers
  the first one.
- **Holding Select to record:** recording starts about 0.7 s after the finger lands, not 0.5 s. The first 0.32 s are needed to
  tell a hold from a press.
- **Battery life, estimated:** in the simulator a day with 10 notes of 30 s keeps the Recorder awake for 13 minutes. With an
  assumed 100 mA awake and the vendor's 1 mA asleep that is about 46 mAh a day, so roughly 10 days with a 500 mAh battery.
  Half of it is sleep, so the sleep current decides. Neither current was measured.
- **A very slow or dying card,** half a second for every access: a long recording loses sound and the screen does not say so.
  Only the log does. Finished notes stay safe.
- **Smallest Bluetooth packets (23 bytes):** a very long recording cannot be fetched that way. Phones and Macs agree on more.
- **Battery:** the voltage curve and the 3.5 V limit for safe writing are estimates.
- **Contacts that bounce unusually long** (more than 40 ms, or once more 35 to 39 ms after the finger is off) count as a press.
- **False certificate:** that a wrong one is refused follows from the settings; no test here shows it.
- **A deletion that waits** for a transfer to end, and then a restart or an empty battery in those seconds: the note is back
  and has to be deleted again. Going to sleep finishes it.
- **Keep the folder with the backups.** If both the ORIGINAL file and the notes beside it are lost, the next backup is called
  ORIGINAL although it holds the new firmware. If only one is lost, the tool notices.
- **Words without a picture:** Reconnecting, Busy and Wi-Fi error are tested or read in the code, but not in the gallery.
- **Many clients that say nothing:** 15 or more on Wi-Fi at once can delay the app by 10 to 13 seconds; the board has 12 connections.
- **Development name:** a development image has its own network name, but Ideas may still find it. So quit Ideas during checks.
- **A press while the Recorder falls asleep:** a very short one can be lost.
- **Files changed on a computer** are recognized by the list check, not at once. Discarded recordings leave gaps in the numbers.
- **Emulator:** the real image was started in Espressif's emulator. It stops where the battery measurement is set up, a part
  that the emulator does not have.
- **The 8-hour run and the Bluetooth check** wait for a Recorder.

## The five most likely problems at the first start

| | What you see | Why | Do |
|---|---|---|---|
| 1 | Runs with a cable, goes off without one | The pin that holds the battery is not set early enough | Stay on the cable. Repeat `selftest`, keep its lines, tell me |
| 2 | Does not wake with the lower button | The wake input was only read from the plan | Development image: it wakes by itself within 2 minutes. Release image: disconnect cable and battery for 10 seconds, connect them again |
| 3 | No sound, or a recording that begins with a thump or is too quiet or distorted | Start time and gain of the sound chip are estimates | If the self-test says that sound **and** clock are silent: raise `kSoundRailMs` in `boards/waveshare_154/facts.h` from 20 to 200. Otherwise note what you hear |
| 4 | Ideas cannot pair, or not again | Pairing uses new settings of the Bluetooth library | Remove the Recorder in the Bluetooth settings of phone and Mac, open Connect, try again |
| 5 | The light blinks slowly, the screen stays old | It crashed three times in a row, perhaps from lack of memory | It can still be flashed: `restore`, or `install dev` and keep the lines on the screen |

In every case `tools/deploy.py restore` should bring the old firmware back (rehearsed, not yet done with a board).

## Look at it

- **Simulator:** `tools/sim.sh`
- **All screens beside the old ones:** `out/gallery/index.html`. It contains private notes from your pictures. Do not share it.
- **Checks, one command each, and your list for one hour:** [VALIDATE.md](VALIDATE.md)

## Decisions you may want to change

Passwords are not encrypted in the flash, the release image installs only after a passed check, capitals are larger than the text
of the spec says because your pictures are, the models for transcription, the radio stations, and the words and symbols.

## Start

```bash
tools/deploy.py check
```

It only reads. [DEPLOY.md](DEPLOY.md) has the rest.
