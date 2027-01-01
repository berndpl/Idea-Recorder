# Deploy to your Recorder

**A new version for a Recorder that already has this firmware** is one command, about 1 minute. Your notes and settings stay:

```bash
tools/deploy.py install release
```

It says whether this version was checked on a real Recorder or only on the computer. Checking is a choice of its own, see
[below](#check-a-version-on-the-recorder). The rest of this page is for the first installation on a board.

One command per step. Each one checks its own result, says what happened and what comes next, and refuses to go on after
an error. Repeating a step is always safe; then repeat the steps after it too. Your old card is never
needed, and nothing here can lock the board.
Steps 1 to 3 take about 8 minutes (estimate) and tell you whether to go on.

**Words:** the *firmware* is the program inside the Recorder; an *image* is the file that holds it. The Recorder has two buttons
on its side, called BOOT and PWR. Like the finished Recorder, the self-test and USB Disk show their picture turned to Down, so hold the
Recorder with PWR on top. Upper and lower on the screen and on this page mean the buttons as you hold it. There is no reset button.

## Before you start

1. **Save your notes.** Sync with Ideas over Wi-Fi and look whether the notes you want are there. Let the Recorder fall
   asleep, take the card out and keep it: the new firmware does not read the old card.
2. **Put in an empty FAT32 card.** This is needed once, for the self-test. Cards up to 32 GB are FAT32 as sold.
   Larger ones must be formatted as FAT32 on a computer.
3. **Quit Ideas** on your Mac, or it may take invented notes into your library.
4. **Connect one Recorder** by USB, with a cable that carries data, and press PWR once to wake it.
5. **Open Terminal** in this project: type `cd` and a space, drag the folder that holds `version.txt` into the window, press
   Return.
6. **Have the tools and the three images ready.** Whoever built the firmware on this Mac has both. Otherwise follow chapters
   2 and 3 of [GUIDE.md](GUIDE.md) first. Run its `export.sh` line before building, or if a step says `This Python lacks`. Step 1 looks for all of
   it and says what is missing, before anything is changed.

## The steps

| | Command | What it does | Good if it says | Time |
|---|---|---|---|---|
| 1 | `tools/deploy.py check` | Finds the Recorder, shows its address and restarts it. Changes nothing. | `Nothing was changed` | 10 s |
| 2 | `tools/deploy.py backup` | Reads the whole memory twice and compares. Keeps it in `~/Recorder-Backups`. It holds your passwords: never share it. | `This is the ORIGINAL` | 3 min |
| 3 | `tools/deploy.py selftest` | Installs a small test program. It tries 12 parts and asks you to press, look and listen. | `All parts work and the card is empty` | 4 min |
| 4 | `tools/deploy.py install release` | Installs the image for daily use. | `it should show Record`, and it does | 1 min |

If all hardware checks pass but the card contains files, the self-test offers **USB Disk** on the upper button. This lets you copy files off the card without a reader. If you deliberately want to reuse the card empty, clear its files on the computer after backing up what you want to keep. Eject the disk, hold the lower button for a second and let go, then repeat step 3. USB Disk never clears the card by itself.

Your notes on the card and your settings are never part of an installation.

## Check a version on the Recorder

Only when you want to, for example after changes to sleep, sound or the start. **Your notes stay on the card.**

1. `tools/deploy.py install dev` installs the development image, the one with commands for checks.
2. `tools/deploy.py verify` runs the checks and writes a report. Leave the Recorder alone meanwhile.
3. `tools/deploy.py install release` brings back the image for daily use.

| Card | What runs | Time |
|---|---|---|
| **With notes** | Start, restarts, memory, and whether all notes are still there. Nothing is written to the card | about 2 min |
| **Empty** | Also recording, screens, press times and transfer, with invented notes that are removed at the end. Adds a line to the performance history (`out/performance.html`) | 5 min, `--full` 40 min |

If it says `LONG CHECK ADVISED`, run it with `--full` when an empty card and time are at hand. For the Wi-Fi checks, write a network
into the file described in [VALIDATE.md](VALIDATE.md), chapter 2.

**To go back to the old firmware,** at any time: `tools/deploy.py restore` (3 min). Good if it says `The old state is back`.
Then put your old card back in. This needs the two files with `ORIGINAL` in their names, so keep a copy of both on another disk.

## If something stops

| You see | Do |
|---|---|
| `No Recorder found` | Press PWR once and repeat the step. Try another cable and USB port. Still nothing: see "Start by hand" below. |
| `Several boards` | Unplug the others. Or repeat the step with the name it shows, such as `tools/deploy.py check --port /dev/cu.usbmodem101`. |
| A part fails in step 3 | Repeat step 3 once. If it fails again, do not install: `tools/deploy.py restore`, and keep the lines you saw. |
| The screen stays white or old after step 4 | Wait 10 seconds, then restart it with `tools/deploy.py check` and ignore what it names as next. Still nothing: `tools/deploy.py restore`. |
| The small light blinks slowly | The Recorder crashed several times in a row and now does only the minimum. Repeat the step, or `tools/deploy.py restore`. |
| `STOPPED` with anything else | Do what the line says. Repeating the step is safe. |
| `This Python lacks` | Run the line it shows in the same window, then repeat the step. |
| `usage:` and `invalid choice` | The command has a typing mistake. Copy it from the table. |

**Start by hand,** if the computer cannot reach the Recorder at all: unplug the cable, disconnect the battery for 10 seconds, hold
BOOT, connect the cable, let go. Now the Recorder only waits for the computer. Repeat the step, and connect the
battery again at the end.

## Good to know

- **Practice first, without a Recorder:** add `--rehearse ~/recorder-rehearsal` to every command. A pretend board is used
  and no port is opened. It also answers the questions of step 3 by itself. Delete that folder afterwards.
- **`CANNOT` in a check** means the check could not run here, not that it passed. Bluetooth and longer checks are
  commands of their own, in [VALIDATE.md](VALIDATE.md), chapter 2. `CANNOT presses` is normal without the private `bench.py`.
- **The first installation clears the settings of the old firmware** (they are in the backup): set up Wi-Fi again in Ideas.
- **The images** are in `build-selftest`, `build-dev` and `build-release`. If a step says that one is missing or changed,
  run the `export.sh` line of [GUIDE.md](GUIDE.md), then build it with `tools/build.sh selftest`, `dev` or `release`.
- **After the first installation,** go through the list for a person in [VALIDATE.md](VALIDATE.md). It takes at most an hour.
