# Status

Phase 1 (without a Recorder) is finished. Phase 2 has begun: on 2026-12-25 the release image, built from commit `e529222`, was
installed on the owner's Recorder after the full check ended without a failure. Later that day the version with Connect over the USB
cable (REQ-WIRE) followed, after the short check. With the real Recorder, Connect opened from Ideas without buttons or a restart, the
Recorder joined Wi-Fi, and the owner's first note arrived in Ideas with its text. On 2026-12-26 the version
of commit `04ba727` followed, after the short check, and took its time zone from Ideas. New in it: the
setting *Privacy → Online* is called *Processing*; lists that open on the back arrow show *Back* as their first row; the interface
is in title caps unless *Settings → Text → Capitals* is on; Home shows ages such as 5m or 4d, keeps Record selected after a
recording and ends with *Settings*; and the radio has four other stations.

Later on 2026-12-26 the next version followed, after the short check: the network settings, the reserve and the start of the radio
are made for stations on another continent (before, it stopped to buffer every few seconds); a radio title changes when its sound is
heard; deleting has its own sound in each sound theme; the volume dots are centered. On the real Recorder each of the four stations
then played for about 80 seconds without running dry, with 8 to 10 s in reserve. Not tried: hours of radio, and radio while a phone
or computer is connected over Bluetooth, for which the connection now takes a slower rhythm. A station can take more than 11 s to start.

The version of commit `e381ca0` followed the same day: Home without recordings shows a waveform, and *Settings* stands apart at the
bottom of the page. Its first short check stopped at `dead_screen`: one recording was saved and another was running, which takes one
press of Select more than the check sends. The second run had no failure. The long check is still due (see `tools/deploy.py verify`).

The version of commit `af542cd` followed the same day, after the short check without a failure: Home without recordings shows an
abstract picture without words, and the Recorder keeps what formatting a note's text cost and reports it to Ideas. Notes formatted by
an older version have no cost. Not tried yet: a cost that arrives in Ideas from the real Recorder.

The version of commit `2eafb34` followed the same day, **without the short check**, which the owner skipped for lack of time: with the
buttons at a side, *Margin* also sets the space at the top and the bottom, and pages use the full height of the screen. The tests on the
computer passed, and its development image started on the real Recorder.

The version of commit `3695545` followed the same day, not checked on the real Recorder: a recording without text shows a drawing whose
form follows its dynamics, the same large on Home and small in the list, and the close symbol sits in the middle of its circle. Its
development image started and showed the drawing. How long the drawing takes there is not measured.

Since then a new version goes straight to the Recorder with `tools/deploy.py install release`, and notes stay on the card. Checking on the
Recorder is a choice; beside notes, `verify` runs only what writes nothing to the card. Tried in rehearsal, not yet on a real one.

The version of commit `cbbadc3` followed the same day, without the checks on the real Recorder: notes in Japanese are readable, which the owner confirmed there. Before, each character showed as
`¤`. Characters outside JIS X 0208, such as Korean, some Chinese and emoji, still do.

After it, a transcribed note on Home shows a large title with its drawing and age below, instead of the beginning of its text.

The version now installed, without the checks on the real Recorder, translates notes in neither German nor English into the language of the interface. The note shows the translation with a
small sign of the spoken language, such as `JP`; the original is in its details. Older notes in Japanese and other scripts are translated
once. The real provider
translated two older notes on the real Recorder; their titles followed with a second version, which makes them from the translation.

After it, lists show the drawing for every recording without text, also where `No speech` stood before.

Free internal memory is 32 KB lower than on 2026-12-25, still five times the limit; probably because Wi-Fi is in use now, not measured.
Results, faults found and everything not tried
yet are at the top of [REPORT.md](REPORT.md). Performance over time: `tools/performance.py`, see [VALIDATE.md](VALIDATE.md), chapter 2.

Next, with the owner:

1. The full check (`tools/deploy.py verify --full`, with an empty card): it covers sleep by itself, which was last checked before the cable was added.
2. Wi-Fi, transfer and app checks, steps in [VALIDATE.md](VALIDATE.md). They need a test network in `.local/test.env`.
3. Sleep current and a day on battery.

The app Ideas for the Mac (iPhone and iPad are in progress) is in `Apps/Ideas`, at the top of the repository; `PRD.md` there describes it. `tests/FirmwareSmoke.swift`
there runs the app's code against this firmware on the Mac. Notes from the real Recorder arrive over Wi-Fi.

A new session continues from this file, [RUBRIC.md](RUBRIC.md), [VALIDATE.md](VALIDATE.md) and the build prompt of the owner.

**The specification** (requirement numbers such as `REQ-OFF-1`), the build criteria and the build prompt are private and not in this
repository. They are in the folder `.local/References/Spec/`, two folders above this project's `version.txt`. The spec stays the reference for features and tests. The simulator runs the firmware's own code and
needs no copy of it; when behavior is changed on purpose, change the spec, [RUBRIC.md](RUBRIC.md) and [TEST-MAP.md](TEST-MAP.md) too.
