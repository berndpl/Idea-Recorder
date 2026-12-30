# Architecture

One application, two boards. Dependencies point one way: **features → services → interfaces ← board**.

| Folder | Holds | May include |
|---|---|---|
| `core/` | Pure decisions: gestures, navigation, layout, text, sounds, WAV and note formats, retry, consent, Connect, protocol logic | Only `core/` and the C++ standard library |
| `platform/` | Interfaces only: screen, buttons, audio, card blocks, clock, battery, light, settings store, network, Bluetooth link, power, tasks | `core/` types |
| `services/` | Long-lived work: recorder, player, note library, sync server, Bluetooth transfer, online processing, radio, sleep | `core/`, `platform/` |
| `app/` | The state machine that joins gestures, screens and services | `services/` and below |
| `boards/sim/` | The Mac board: window, pseudo terminal, disk image, faults, fast time | `platform/` |
| `boards/waveshare_154/` | The reference board: drivers and ESP-IDF | `platform/`, ESP-IDF |
| `boards/stub/` | An empty board that proves a third one needs no change elsewhere | `platform/` |
| `tests/`, `tools/` | Tests, contract clients, stand-in servers, font and gallery tools. `tests/drivers/` runs the board's decisions, `tests/glue/` its calls into ESP-IDF against a stand-in | Anything |

`tools/rules.py`, part of the test command, checks the direction of every include, that no eFuse is written, and that every
test named in [TEST-MAP.md](TEST-MAP.md) exists. Each board offers the functions of `platform/start.h`; `firmware/` and the
simulator call them and nothing else to begin.

## Who does what at the same time

| Task | Priority | Owns | Never waits for |
|---|---|---|---|
| Buttons | Highest | Time-stamped edges in a queue | Anything |
| Capture | High | Audio buffers planned at start | Screen, card, network |
| Card writer | Medium | The open recording | Screen, network |
| App | Medium | All interface state | Network; a card read is bounded per press |
| Screen | Medium | The panel; draws the newest frame only | Everything else |
| Sync, Bluetooth, online | Low | Their connection and one transfer buffer each | Each other |

Tasks exchange messages and fixed buffers, not shared state. Capture has a memory ring large enough to survive a slow card.

## Storage

The card keeps one folder per hundred notes. Audio is the truth; everything else can be rebuilt.

- **Replace safely:** write a new file with length and checksum into free space, flush, then exchange it with the old one in one journaled step.
- **List:** a compact index file with one fixed-size record per note, so Home reads a few kilobytes whatever the number of notes. Totals for the Storage page are kept in it.
- **Numbers:** the highest number ever used is stored twice on the card and never goes down.
- **Marker file:** identifies the card as belonging to this firmware. A card with another version's notes is never written.
- **Texts of a note** are files of their own. The list holds only what a row needs, so a damaged text never hides the note.
- **Journal:** folders, FAT, list and counters change together. Their new sectors are first written to a journal inside the marker file, then to their places; new file contents go into free space before that. After a power cut the next start completes the journal or ignores it. So every change is whole or absent, and no clusters are lost. The cost is about twice the writes for these few sectors; sound is written once.

## Time and memory

Shared code asks an interface for the time. The simulator can run it on a deterministic, accelerated schedule, or on real threads for race checks. Large buffers live in external memory, are allocated at start and are counted. Shared code uses whole numbers for drawing and single precision for audio.

The first page of the note list, at most 48 KB, stays in external memory as one piece: the app asks for it every few minutes,
and then the card is not needed. The price: it may still be served while the card briefly fails.

The screen's supply is off during sleep. That saves current and costs one full refresh after each wake.
