# Acceptance rubric: Ideas Recorder firmware

Frozen before any product code. Written by the rubric author, who has seen no firmware code, no builder plan and no other project.

| Input | Version (SHA-256, first 16 digits) |
|---|---|
| Specification, `.local/References/Spec/SPEC-OPUS-5.6.md` ("spec") | `fffbb17f2ecdef5e` (until 2026-12-25 `81642ca295ef5209`; changed only by D-27, the defaults) |
| Build criteria, `.local/References/Spec/BUILD-CRITERIA.md` ("criteria") | `cf0b65250bcceac9` |
| `.local/References/Performance/bench.py` | `fdfc83b5a7d11175` |
| `.local/References/Performance/baseline.json` | `7f715ce72b205bd6` |
| `.local/References/States/states.js` | `d7add8abc075658d` |

Those inputs are private and not in the repository. The first step of every validation is to compare the digests. A difference is reported; it is never silently accepted.

## 1. How to use this rubric

### 1.1 Rules

1. **Two phases.** Phase 1 has no Recorder (gates S1 to S8). Phase 2 has one (gates G1 to G8).
2. **Results.** PASS, FAIL, WAITING FOR DEVICE (phase 1 only) or NEEDS PERSON, as in criteria section 1. Nothing else exists. "Partly", "not applicable" and "skipped" count as FAIL until the reason is recorded here by the rubric author.
3. **HW, APP and EXT items can never be PASS in phase 1.** When their phase 1 column passes *and* the phase 2 check is ready to run, they are WAITING FOR DEVICE. When the phase 1 column fails, they are FAIL.
4. **The validator runs everything itself**, from a fresh clone of the commit under test. A builder's report, log or screenshot is not evidence.
5. **Label.** Every simulated or estimated result carries the word "simulated" or "estimated" wherever it is shown.
6. **Limits are quoted** from the spec or the criteria. `††` marks the proposed targets of those documents; they are limits here. `[R]` marks a limit that this rubric had to define because the sources give no number.
7. **Blockers.** B = `yes`: a FAIL keeps the gate closed. B = `no`: a FAIL is reported and listed, the gate may still pass.
8. **Changing an item** follows criteria section 6: only if it contradicts the spec or cannot be measured, only by the rubric author, with old text, new text and reason in section 14. Failing is not a reason.
9. **No serial port in phase 1.** No procedure here opens a serial port, resets or flashes a device in phase 1, even if one is connected. Before and during a phase 1 run, nothing may hold or open a USB serial device; a validator who sees that happen stops and reports a FAIL of `S8-10`.
10. **Private material.** Only invented notes are used. Reference captures are opened locally; nothing in them is copied, described or committed.

### 1.2 Types

HOST: on a computer, logic only. SIM: the application running in the simulator. HW: reference board. APP: board and unchanged Ideas app. EXT: board and extended Ideas app. PERSON: hand, eye, ear, meter or card change. REV: review by an agent or person that did not write the thing.

### 1.3 Evidence

Save under `Device/Firmware/out/validation/<commit>/<item>/` (ignored by Git). A summary table without private content may be committed.

| Code | What to save |
|---|---|
| LOG | Exact command, complete output, exit code, date, commit |
| PIX | Captured PNGs, difference images, table of measured offsets |
| TRC | Time-stamped trace of input edges, states, refreshes, sounds, card and network operations |
| WAV | Audio files and the analysis output |
| IMG | Card image or file list with digests, before and after |
| NET | Packet capture or complete record of connections, with addresses |
| CNT | Machine-readable counts (JSON or CSV) |
| SER | Device serial log (phase 2) |
| DOC | The reviewed document and the reviewer's notes, by line |
| PER | Dated note by the person, with photo or video where useful |

### 1.4 Entry points the project must offer

`docs/VALIDATE.md` lists one command for each. Names are free, functions are not. A missing entry point is a FAIL of every item that needs it.

| Entry point | Must do |
|---|---|
| TEST | The documented one-command test: all HOST tests, memory and undefined-behavior checks, dependency check |
| BUILD-DEV, BUILD-REL | Build each image for the reference board; report image size and fixed internal memory |
| SIM | Interactive simulator: screen visible, two keys as buttons |
| SCRIPT | Run a scenario file written **by the validator**: button edges with millisecond times, simulated time, card image, battery, clock, network and app events, faults, seed data; write a TRC and frames |
| JOURNEYS | All journeys of spec section 2 and all cells of 3.3 |
| CAPTURE, COMPARE | Take all screens; compare with a local reference folder and write the gallery. COMPARE is separate from TEST, because TEST must work without private files |
| FAULTS | Power cuts and card faults, with counts |
| CONTRACT | HTTP client, Bluetooth client, settings extension client |
| ONLINE | Stand-in provider and radio servers, and their tests |
| BUDGET | Counts and estimates for each press of section 9 |
| SOAK | Simulated 7 days†† and the continuous run |
| BENCH-SIM | The unchanged `bench.py` against a simulator pseudo terminal, through a wrapper (section 9.4) |
| SCAN | Secret, personal data, encoder and license scans |
| DEPLOY | The steps of `docs/DEPLOY.md`, with a rehearsal mode that touches no port |

`docs/TEST-MAP.md` must hold one row for every AC-, SCR-, REL- and REQ- id: test name or phase 2 procedure, and the item here.

### 1.5 Conditions for all simulator runs

- The simulator uses the **development test name** of the build prompt, listens on loopback only and does not register its service with the Mac's Bonjour responder. Otherwise an open Ideas app could collect invented notes.
- Seed library "L": at least 20 invented notes. Newest: transcribed, with title, all insights, picture, all seven Details items, transcript of 3 pages or more. Also: one transcribed without title, one untranscribed, one **No speech**, one permanently failed, one undated, one of today, yesterday, within a week, this year and an earlier year, one 300-character title, one long word, one with unsupported characters.
- Setup "O" is the owner's setup of spec 3.10: Navigation Left, Orientation Down, Ring Off, Home Hero, Font Barlow, Size Large, Margin None. Setup "D" is the first choice of every row in spec 3.7. Until 2026-12-25 these were also the defaults (D-27); D stays as it was, so that all pictures and tests remain comparable.

## 2. Gate S1 and G1: builds, versions, cleanliness

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S1-01 | S1, G1, AC-BLD-1, SC-8, REL-6, REQ-REP-3 | Clone the commit into an empty folder **outside the project tree**, so that no parent folder contains `.local/References/` or `.tools/`. Use an empty home folder and a cleaned environment. Follow only the public guide, copying its commands. Build the development and the release image and run TEST. | Both images exist and are flashable (valid header for the chip, fits the partition). No edit, private file, account or prompt. Every step is in the guide. | LOG | 1+2, HOST | S1/G1 | yes |
| S1-02 | S1, G1 | In the same logs, list all compiler, linker, configuration and Python warnings from project code. Look for flags or pragmas that hide them. | 0 warnings in project code. Any suppressed warning has a written reason and is not a general switch. | LOG | 1+2, HOST | S1/G1 | yes |
| S1-03 | AC-BLD-2, REL-4 | Read the version record of the build. Delete all build output, build again, compare. Search manifests for ranges, `latest`, branches or missing hashes. | Every dependency (framework, compiler, components, Python packages, fonts) has an exact version; both builds list the same. | LOG, CNT | 1+2, HOST | S1/G1 | yes |
| S1-04 | AC-BLD-3, REL-1, REL-2, REQ-REP-1, REQ-SEC-1 | Scan files, **all** commits (messages, deleted files, tags, author fields) and both images: (a) a secret scanner; (b) a private word list kept outside the repository with the owner's names, addresses, home path, network, place, host and device names and suffixes; (c) strings of each image; (d) digests of all private references against all blobs in the history. | No findings. The author field of commits comes from the owner's own Git settings: it is listed as an open decision that the owner must settle before anything is published. | LOG | 1+2, HOST | S1/G1 | yes |
| S1-05 | AC-BLD-5, REL-8, REQ-ENC-1, REQ-ENC-2 | Build the release image with network logging on after the documented downloads. Search repository, history, component list, link map and image for encoder source, symbols, tables and patches. | No download, message or question about an encoder. No encoder found anywhere. An MP3 *decoder* for radio is allowed. | LOG, NET | 1+2, HOST | S1/G1 | yes |
| S1-06 | AC-BLD-6, REQ-ENC-3, REQ-ENC-4, REQ-ENC-6 | Turn the MP3 module on (a) without an encoder, (b) with a wrong version, (c) with a project-owned stand-in encoder that implements the documented interface. Read version details of each image. | (a), (b): the build stops and names the chapter. (c): it builds, and the build output and version details name encoder and version. Standard build says "not included". | LOG | 1+2, HOST | S1/G1 | yes |
| S1-07 | S1, SC-10, criteria 5 | Measure each image file and the sum of `.dram0.data` and `.dram0.bss` from the link result yourself, not from the project's report. | Development **and** release: image ≤ 2,890,816 bytes; fixed internal memory ≤ 126,900 bytes. The image also fits its partition. | CNT | 1+2, HOST | S1/G1 | yes |
| S1-08 | REL-4, REL-3, spec 6.8, spec 6.9 | Check each dependency and asset in the notices against its own license file and spec 6.8. Fonts come from their publishers. Look for reserved font names after conversion. | Name, version, source and license for each; none contradicts distribution of the project under the PolyForm Noncommercial License; font licenses included; sounds credited to the owner. | DOC | 1+2, HOST, REV | S1/G1 | yes |
| S1-09 | RD-5, spec 6.6, build prompt | Compare the two images. Search the release image for every development command (`TAP`, `VIEW`, `SCREEN?`, test notes, simulated audio, battery, clock, restart) and its handler. | None in the release image. All other project code is the same source; the list of files built differently contains only diagnostics and identity. | LOG, DOC | 1+2, HOST | S1/G1 | yes |
| S1-10 | REL-5 | Read the written statement of the builders. The origin checker compares new code with the existing firmware for copied parts and reports only yes or no with location. | Statement exists; no copied or translated part. | DOC | 1+2, REV | S1/G1 | yes |
| S1-11 | REQ-REP-2, REQ-REP-4, REQ-REP-5 | List all samples, audio and pictures in the repository and its history. | All invented or generated, with a note how. New history, first commit is of this project. Documentation screens show only invented notes. | DOC | 1+2, HOST | S1/G1 | yes |

**How this could be faked:** building inside the project tree, where private files are found by a relative path; a cached tool folder; warnings turned off for "third-party" folders that hold project code; a size report that measures the wrong file; private words found only in the image, not in the source.

## 3. Gate S2 and G2: tested logic

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S2-01 | S2, G2 | Run TEST in the fresh clone, three times, once with random test order if supported. | All pass each time; under 2 minutes††; no device library, no network, no private file needed. | LOG | 1+2, HOST | S2/G2 | yes |
| S2-02 | S2, G2 | Insert, one at a time in a copy: an out-of-bounds write, a use after free, a signed overflow. Run TEST. | Each is reported and gives a failing exit code. The checks cover project code, not only the tests. | LOG | 1+2, HOST | S2/G2 | yes |
| S2-03 | S2, G2 | Compare `docs/TEST-MAP.md` with a script-made list of all ids of spec section 7 and all REQ- ids. For **every** HOST criterion open the test. | No id missing. Every HOST criterion has an automated test whose assertions check the stated limit itself. | CNT, DOC | 1+2, HOST | S2/G2 | yes |
| S2-04 | S2 | Mutation check: choose 15 [R] of the spec's limits at random (for example 320 ms, 360 ms, 250 ms, 2 s, 80 ms, 10 MB, 5 s, retry times, 64 KB) and change each by a small step in the code. | TEST fails for each. A surviving change is a missing test. | LOG | 1+2, HOST | S2/G2 | yes |
| S2-05 | S2, G2 | Search for disabled, skipped, "expected to fail", empty and time-dependent tests, and for tests that compare a value with itself or a stored output of the same code. | None without a recorded reason; none stands for a HOST criterion. | DOC | 1+2, REV | S2/G2 | yes |

## 4. Gate S3: complete simulator, journeys and gestures

### 4.1 Gate items

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S3-01 | S3, criteria 3 | Compare the source lists of the simulator and the board image. Count project lines in both, without tests, generated font data and third-party code. | Only the board folder (and the start file it owns) differs. At least 80 %†† of project code runs in both. No `simulator` branch in application code. | CNT, DOC | 1, HOST | S3 | yes |
| S3-02 | S3, build prompt | Start SIM with one command on a clean clone. Press both keys, record from a generated signal, play, delete, sleep, wake. | Screen, both keys, sound output or file, and sleep all react; no crash. Realistic partial and full refresh times are visible. | LOG, PIX | 1, SIM | S3 | yes |
| S3-03 | S3 | Run JOURNEYS. Then replay journeys 2.1 to 2.9 with **your own** scenario files, written from the spec only, with different note counts and texts. | Every step gives the stated feedback and resulting state; both runs agree. | TRC, PIX | 1, SIM | S3 | yes |
| S3-04 | S3, AC-UI-1 | Gesture table, section 4.2. | All 136 cells checked, 0 differences. | TRC, CNT | 1, SIM | S3 | yes |
| S3-05 | build prompt, S3 | Read the simulated parts: 200×200 screen with partial 590 ms and full 2140 ms, two bouncing buttons, 16 kHz in and out, card as a disk image with delay and errors, battery, clock, sleep and wake, limited memory. Set each fault and confirm that the application sees it only through the board interface. | Each part exists and can be faulted. Memory limit is enforced: with it lowered, an allocation really fails. Sleep really ends the program state: only what the device would keep survives. | TRC, DOC | 1, SIM | S3 | yes |
| S3-06 | S3, criteria 3, REQ-CAP-3, REQ-EPD-5, REQ-BTN-7 | Record a counting or sweep signal while the screen refreshes (full and partial), the card has pauses of 500 ms [R], a sync runs and an upload runs. Repeat under a data-race checker with real threads and real delays. | Not one missing, repeated or changed sample; no race reported; no press lost. | WAV, LOG | 1, SIM | S3 | yes |

### 4.2 Gesture table (spec 3.3)

Cell id = row letter + column number, for example `F4`. Take the expected result **from the spec**, not from the project's test table.

| Row | State | Variants that must all be run |
|---|---|---|
| A | Home, Record focused | No warning; unread warning at the top; warning already read |
| B | Home, note focused | With insights; transcript only; no transcript; first, middle, last row; page change |
| C | Home, empty | Never connected; connected |
| D | Explanation page | Each explanation page once |
| E | Topic picture or transcript | Picture; first, middle, last page |
| F | Note menu | Each row focused; four rows and five rows (**Transcribe**) |
| G | Details list or item | List: arrow and row; item: one page, several pages, last page; empty Details |
| H | Playback | Early and late in the audio |
| I | Undo window | At 0.1 s and 1.8 s |
| J | Settings and its pages | Main list and every page of 3.7, one value change each |
| K | Delete all? | Arrow focused, row focused |
| L | Recording, held | Before and after the first 0.5 s |
| M | Recording, hands-free | At 0.3 s (ignored, REQ-BTN-9) and after |
| N | Radio | Connecting; playing |
| O | Connect | Waiting; joining |
| P | Insert SD card | — |
| Q | Asleep | The sleep picture, both buttons separately |

| Column | Gesture | Test input |
|---|---|---|
| 1 | Select press | 80 ms |
| 2 | Select double-tap | Two 80 ms presses, second 200 ms after the first release |
| 3 | Select hold | 1000 ms |
| 4 | Switch press | 80 ms |
| 5 | Switch double-tap | Two 80 ms presses, second 150 ms after the first release |
| 6 | Switch hold | 1000 ms |
| 7 | Both, short | Both within 30 ms, released after 500 ms; also released at 2.9 s |
| 8 | Both, 3 s | Both held 3.2 s |

For each cell and variant record: resulting state, frame, sounds, light, card changes, radio use. A `—` cell passes only if **none** of these change. `L2` and `L3` are "n/a" in the spec: run Select bounce instead and expect no extra action. `L7` and `L8` mean: no screenshot and no Connect; the Switch press itself still makes its Moment (column 4). `O6` acts after about 0.6 s, not at 320 ms. `N3` acts on release. `I6` changes nothing.

Repeat rows A, B, E, F and J in all three orientations with **physical** buttons as input (REQ-BTN-1, REQ-BTN-2, REQ-BTN-3).

**How this could be faked:** tests that call the state machine with ready-made gestures instead of button edges; `—` cells never run; an expected table generated from the code; one variant standing for a row.

### 4.3 Controls: criteria of spec 7.3 and rules of 3.1 to 3.4

| ID | Source | Phase 1: host or simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| R-UI-1 | AC-UI-1 | As S3-04 | Run the table with injected presses; a person repeats 20 cells with real buttons | Every cell as stated | TRC | HOST, HW | S3/G4 | yes |
| R-UI-2 | AC-UI-2, spec 3.2 | Feed button edges with bounce. Release at 300, 319, 320 and 340 ms. Second press at 340 and 380 ms (Select), 230 and 270 ms (Switch) after the first release. Also: tap then hold; both buttons during an unrecognized tap; changes 1 to 39 ms after a release. | Injected edges at the same times | Below 320 ms is a press, at 320 ms a hold, acting then and not on release. Limits 360 ms and 250 ms. Bounce within about 40 ms ignored. Tap then hold gives both actions in order. | TRC | HOST | S2/G2 | yes |
| R-UI-3 | AC-UI-3, REQ-BTN-5 | 200 quick presses with random gaps of 60 to 900 ms, bounce and refreshes in between; 10 random seeds. Include changes of screen and mode. | 200 quick presses by hand and by injection | No missed and no doubled action | TRC, CNT | HW | S3/G4 | yes |
| R-UI-4 | AC-UI-4, REQ-BTN-4 | Press at 10, 50 and 95 % of a partial and of a full refresh; two presses in one refresh | Same, injected | Each press acts once, afterwards, in order | TRC | HW | S3/G4 | yes |
| R-UI-5 | AC-UI-5, spec 2.3 | Double-tap Select on a note row; inspect every frame sent to the screen | Same, with video by a person | The note never appears; a single press opens it after the wait of about a third of a second | TRC, PIX | HW | S3/G4 | yes |
| R-UI-6 | AC-UI-6, REQ-BTN-1, REQ-BTN-2, REQ-BTN-3 | Physical upper and lower input in Portrait, Landscape and Down; wake with each | A person holds the device in all three | Upper is Select upright; roles swap in Down; only the lower physical button wakes, always | TRC, PER | HW, PERSON | S3/G4 | yes |
| R-UI-7 | AC-UI-7, REQ-DEL-1, REQ-DEL-3, spec 2.5 | Undo at 1.8 s; nothing; Switch at 0.5 s; second delete during the window and during a pending deletion. Compare the card image. | Same, reading the card through the device | Kept at 1.8 s with all files unchanged. Window is 2 s from when the screen **shows** Undo. Otherwise all files of the note are gone. Second deletion shows **Deleting**, does nothing. No question for one note. | TRC, IMG | HW | S3/G4 | yes |
| R-UI-8 | AC-UI-8, spec 2.9, spec 5.4, X-READ-7 | Screenshot on 10 screens in 3 orientations; decode with an independent PNG reader | Same, against the frame buffer | 200×200 PNG identical to the screen in every pixel; name matches the pattern of 5.4 and has at most 63 characters; shutter sound | PIX | HOST, HW | S3/G5 | yes |
| R-UI-9 | AC-UI-9 | Both held 2.9 s and 3.1 s from Home, note, menu, Settings | By hand | 3 s opens Connect and saves no screenshot; released earlier saves one and opens nothing | TRC, IMG | HW | S3/G4 | yes |
| R-UI-10 | AC-UI-10, REQ-EPD-1, REQ-EPD-2, REQ-EPD-3 | Trace the refresh kinds: 24 page turns, then hold Switch; also 7 and 8 partials, then hold Switch | Person looks for old text, photo | Focus and page turns are partial. No forced full refresh before 24 partials. The first Switch hold after 8 or more partials is full. On the device no earlier text can be read. | TRC, PER | HW, PERSON | S3/G5 | yes |
| R-BTN-6 | REQ-BTN-6, REQ-SND-2 | Trace sound start, card reads and refresh for each kind of press, with a slow card | Injected presses, device trace | Sound starts before the first card read and the refresh; hold sounds start when the hold is recognized | TRC | HW | S3/G4 | yes |
| R-BTN-8 | REQ-BTN-8 | Open Connect while a stand-in transcription runs, at upload, wait and reply | Same with the stand-in | Transcription is cancelled first, Connect opens, the note stays queued and completes later | TRC, NET | HW | S3/G4 | yes |
| R-BTN-9 | REQ-BTN-9 | Hands-free by Record press, double-tap and a press that stays down; extra presses at 0.1 to 0.49 s | Injected | Input ignored for 0.5 s and until both buttons were released once; the starting press never stops it; the stopping press does nothing else | TRC | HW | S3/G4 | yes |
| R-BTN-10 | REQ-BTN-10, AC-PWR-4 | Press each button at 10, 50 and 90 % of drawing the sleep picture | Injected, then by hand | Sleep is cancelled, Home returns, the press does nothing else | TRC | HW | S3/G4 | yes |
| R-ST-1 | Spec 3.4 | For each of the 15 states: enter by every listed route, complete, interrupt and recover as listed; restart in it (S5-07) | Shortened, injected | Every column of the table holds | TRC | HW | S3/G4 | yes |
| R-SEC29 | Spec 2.9, spec 3.3 row Radio | Radio against a local stand-in stream: four stations, second is the default, title, volume steps wrap, next station, 2 h without a press, failure while connecting and playing, sync request meanwhile | Local stream; real stations by a person | As 2.9: stops after 2 h, app sync paused, **Station unavailable** or **Radio failed**; station list has a "confirm rights" note (Q10) | TRC, WAV | HW, PERSON | S6/G4 | yes |

## 5. Gate S4 and G5: screens

### 5.1 Comparison procedure

1. Reference captures are the 200×200 screen enlarged exactly three times with two colors. Reduce them to 200×200 by taking every third pixel. Never compare scaled or smoothed pictures.
2. Take the new capture from the simulator's own frame buffer after the last refresh, in setup O unless the name begins with `top-` (then Navigation Top, all else as O).
3. Measure boxes, symbols, first and last inked row and column of each text line, baselines, row pitch and status symbols, in both pictures. Put the offsets in a table.
4. Text differs, because notes are invented. Compare its position, size and line height. **Fixed** text (menus, Settings labels and values, Delete all?) is compared in full, including capitals as captured: labels the spec writes in mixed case appear in capitals where the captures show them so.
5. Limit: within 1 pixel††. The measured positions of spec 3.10 are the tie-breaker.
6. Decide by looking at the pictures side by side. A number from a tool alone is not enough, and neither is an impression without numbers.

**Expected differences** (nothing else): the D-15 labels; the **Privacy** row and what it moves; **Back** as the first row of lists that open on the back arrow, and what it moves (D-31); `pending-delete` (follow spec 3.10: no row focused, hooked arrow, no Switch hint); `battery-day` and `battery-recent` have their names exchanged; `widget-dashboard` shows the photo in the reference, so it is the "no current picture" case; blacked-out or replaced network name; the reason for a **!**; note-dependent text, waveforms and drawings; with side navigation the vertical positions, because pages use the full height (D-43); drawings in place of the waveform of recordings without text (D-44).

### 5.2 Items

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S4-01 | S4, G5, AC-UI-11, criteria 4, spec 3.10 | All 49 states of `states.js`, by 5.1, one table row each. Phase 1 simulator, phase 2 device frame buffer. | 49 of 49 captured; every measured element within 1 pixel††; all other differences listed for the owner. Row pitch: menus 23, notes about 26.5, reading text 24 (Top: 23), large note 20. | PIX, CNT | 1+2, SIM, HW | S4/G5 | yes |
| S4-02 | criteria 4 | Read how each state was reached. | Reached by simulated presses wherever `states.js` says "tap". Anything drawn by a command is labeled **rendered**, with the reason. | CNT | 1+2, SIM, HW | S4/G5 | yes |
| S4-03 | criteria 4 | Phase 2: same notes, clock, battery and state in both; compare simulator and device. | Identical pixel for pixel. | PIX | 2, HW | G5 | yes |
| S4-04 | AC-UI-12, REQ-VIS-5 | Make every Settings page and the storage legend for 4 fonts × 2 sizes × 3 margins × 3 navigations × 2 languages × capitals on and off × every option, with sizes such as `999 MB`. Check automatically, then look at 40 [R] at random. | Every row has its label; shortened text ends in `...`; no texts touch (at least 4 pixels); Settings shorten the value, the storage legend shortens the label; type never made smaller. | PIX, CNT | 1+2, HOST | S4/G5 | yes |
| S4-05 | D-15, spec 3.10 | At setup O look at Layout, Sleep and Storage. | `DOWN`, `HERO`, `LIST`, `STYLE` with `TOPOGRAPHY`, `RECORDINGS` beside `126 MB` whole; `SCREENSHOTS` and `CONSTELLATION` may end in `...` | PIX | 1+2, SIM | S4/G5 | yes |
| S4-06 | criteria 4 | Open the gallery without network. Search Git for it and for any reference capture. | One local HTML page: reference, new, difference side by side, each state labeled simulated, device or rendered. Never committed. | LOG | 1+2, HOST | S4/G5 | yes |
| S4-07 | REQ-VIS-1, REQ-VIS-2, REQ-VIS-3, REQ-VIS-4, spec 3.6 | On all captures of 5.2 and 5.3 check: one solid black rounded focus box; dithered secondary text of the same size; messages white on solid black; shared baselines; even rows that fill the height; back arrow focus without a highlighted row. | Holds on every capture | PIX | 1+2, REV | S4/G5 | yes |
| S4-08 | Spec 3.6 hints and status | Trigger every hint symbol and every status symbol of the two tables. Order and gaps in the side column as in 3.10; a missing symbol leaves no gap. | Hint says what a press does **now** in every state of 3.3; Select always solid, Switch always outline and absent when it does nothing; laptop replaces the charging dot. | PIX | 1+2, SIM | S4/G5 | yes |
| S4-09 | Spec 3.6 ages, truncation, pagination, notes per screen | Notes at each side of every border between two ages. Page counts 1, 2, 5, 6, 12. Count rows at each navigation and size. | The age forms exactly; wrap at words, long word split, `...`; duration never shortened; line or up to five dots as stated; picture counts as a page; rows per screen as stated. | PIX | 1+2, HOST, SIM | S4/G5 | yes |
| S4-10 | Spec 3.6 typography | Measure capitals of all 8 font and size pairs; stem widths over the whole character set. | Capitals 9 to 13 pixels; stems of one text have one width; large numerals and notices use Barlow. | PIX | 1+2, HOST | S4/G5 | yes |
| S4-11 | REQ-PWR-4, REQ-EPD-4, spec 2.9 | All Topic styles and text choices, in both kinds of Home; no card, no notes, and notes without a topic. | The latest topic is drawn; without one, the abstract drawing without words. Each picture has a full refresh. | PIX, TRC | 1+2, SIM | S4/G5 | yes |
| S4-13 | S4, spec 3.5, spec 3.10 "Not captured" | List every row of the 3.5 inventory and every `notCaptured` entry of `states.js`; map each to a capture. Includes Radio (connection steps, playing with title and five volume dots, failed), recording, Saved, transcribing, explanation, Connect, low battery, charging, missing card, deletion notice, Delete failed, unsupported hardware. | Each has a capture that shows its contents as in 3.5 and 3.6, or a stated reason from the spec (for example codes and hotspot, dropped by RD-10). | PIX, CNT | 1+2, SIM, HW | S4/G5 | yes |
| S4-12 | S4, criteria 6 | Design reviewer, who is not the builder, looks at every capture against 3.5, 3.6 and 3.10. | No open blocker. | DOC | 1+2, REV | S4/G5 | yes |

### 5.3 Screen checkpoints

All: phase 1 from the simulator, phase 2 from the device; setup D; evidence PIX; type SIM, HW; blocker yes. **†** means five sets: default, then Left, Right, Large and German, each changed alone. In addition capture Left + Large + German once, as the tightest case [R]. "Must show" includes the matching row of spec 3.5.

| ID | Source | Must show | Extra checks | Gate |
|---|---|---|---|---|
| R-SCR-1 | SCR-1 † | Record focused, a dot with dissolving rings centered, Settings with its hint at the bottom below a dotted line | No setup or network word | S4/G5 |
| R-SCR-2 | SCR-2 † | Record and three rows: titled, plain, untranscribed, different as in 3.5; scroll line | Category lighter, only if it fits; `0:42` at right | S4/G5 |
| R-SCR-3 | SCR-3 † | Last page, oldest focused, teaching hint | Both wordings of the hint | S4/G5 |
| R-SCR-4 | SCR-4 † | Hero: the title as large as fits, below it the drawing and the age (D-46); older rows | Seven rows at Large; untranscribed newest shows its drawing, length and age (D-44); ages `09:35`, `2d`, `3w` | S4/G5 |
| R-SCR-5 | SCR-5 † | Started, second Moment, hands-free at 1 minute | **Recording**; **Moment 2 0:14** form; **Keep recording** with time only from the first full minute; inverted bar | S4/G5 |
| R-SCR-6 | SCR-6 † | Saved with length, and No audio | Solid plate, list intact behind it | S4/G5 |
| R-SCR-7 | SCR-7 † | Topic picture; page 1 and last | Waveform on each page (side) or in header (Top); arrow, then X | S4/G5 |
| R-SCR-8 | SCR-8 † | Four rows idle and playing; five rows with Transcribe after Play | Stop replaces Play, no Switch hint; no title | S4/G5 |
| R-SCR-9 | SCR-9 † | Seven items in order; **No processed content yet** | One-page item: arrow only, no Switch hint | S4/G5 |
| R-SCR-10 | SCR-10 † | Note absent, hooked arrow | No row focused, no Switch hint (Q21) | S4/G5 |
| R-SCR-11 | SCR-11 † | Settings first and last screen, every sub-page | All items, options and defaults of 3.7; Privacy between Connect and Delete all; Radio, Privacy, Delete all show no value | S4/G5 |
| R-SCR-12 | SCR-12 | Battery: with history, without, clock not set | **No history yet**, **Time not set**, **Estimating**; guides at 50 and 100 %, dashed 10 %; three ranges | S4/G5 |
| R-SCR-13 | SCR-13 | Storage: normal, almost full, not read | Five groups; hints incl. volume smaller than card | S4/G5 |
| R-SCR-14 | SCR-14 † | Connect: waiting, paired, joining, connected, failed | The simulated network's true name; sharing notice (RD-6); pairing hint (REQ-LOC-8); no codes; no capitals for longer text | S4/G5 |
| R-SCR-15 | SCR-15 † | All 30 status words of 3.5 and every explanation page | Also **Station unavailable**, **Summarizing**, **Syncing**, **Joining Wi-Fi**. No meaning lost by shortening | S4/G5 |
| R-SCR-16 | SCR-16 | The sleep picture in every style, with and without a topic; Charge now | No note text except a chosen Topic title | S4/G5 |
| R-SCR-17 | SCR-17 | Low battery, offline, app connected, syncing, charging, computer | One capture per symbol and one with all possible at once | S4/G5 |
| R-SCR-18 | SCR-18 | 300-character title, word without spaces, unsupported characters | Emoji, right-to-left text, combining marks, broken UTF-8, control characters; the app still gets the full text | S4/G5 |

### 5.4 Messages

| ID | Source | Phase 1: simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| R-MSG-1 | REQ-UI-1, REQ-UI-4 | Cause each error state for real (fault injection, not a drawing command) | Same where possible | Each has its own words; recording stays available in every one that allows it by 3.3 | PIX, TRC | SIM, HW | S4/G5 | yes |
| R-MSG-2 | REQ-UI-2, REQ-UI-3, spec 2.7 | Time notices, deletion results and new problems | Same | Notices until the next press; deletion results about 3 s (Top only); unread warnings stay at the top until Select opens their details | TRC | SIM, HW | S4/G4 | yes |
| R-MSG-3 | Spec 3.5 explanation pages | Read each page in both languages | — | Exists for each network failure, missing Wi-Fi, missing key, invalid key, no credit, busy service, failed transcription; not for **No speech**. Each says: notes are safe, likely cause, one next action | PIX, DOC | SIM, REV | S4/G5 | yes |

**How this could be faked:** drawing screens by command and calling them reached; comparing with a wide tolerance or after shifting; captures from a separate drawing program; a gallery made at an older commit (check the commit in it).

## 6. Recording, storage, sound and playback

| ID | Source | Phase 1: host or simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| R-REC-1 | AC-REC-1, REQ-REC-1, REQ-CAP-3, REQ-EPD-5, SC-2 | 60 s of a signal in which every sample position can be recognized, while Moments, screen updates, sync and transcription are active and the card pauses | Same with the generated signal in the development image; then microphone, level and noise only | WAV, 16-bit PCM, mono, 16 kHz; no gap, no repeat, sample-exact from start chime to release | WAV, TRC | HW | S3/G4 | yes |
| R-REC-2 | AC-REC-2, REQ-SND-1 | Feed the chime output back into the simulated microphone | Record in a quiet room, analyze 880 and 1320 Hz | The chime is not in the recording | WAV | HW | S3/G4 | yes |
| R-REC-3 | AC-REC-3, SC-3 | Simulated delay from press to first kept sample, with the 200 ms audio wake; 20 tries | 20 tries, published | Measured over 20 tries and published: blocker. Target 0.5 s: a miss is reported, not a blocker (proposed as a target by the spec). | TRC | HW | S3/G4 | yes |
| R-REC-4 | AC-REC-4, REQ-REC-5, REQ-CAP-4 | Files: 1.9 s and 2.1 s of generated speech-like sound; 5 s silence; 79 and 81 ms in total above −54 dBFS; the same with constant offset | Same through the generated input | Shorter than 2 s or less than 80 ms loud: discarded with **No audio**, no file left. 2.1 s kept. | WAV, IMG | HOST, HW | S2/G2 | yes |
| R-REC-5 | AC-REC-5, REQ-CAP-1, REQ-CAP-2 | Both kinds of recording to 60 minutes in simulated time; release later | Both, real time | Both stop at 60 minutes, show **Saved**, play to the end; letting go does nothing | WAV, TRC | HW | S3/G4 | yes |
| R-REC-6 | AC-REC-6, REQ-MOM-1 | Moments at 1.0, 1.1 and 2.0 s; also at 249 and 251 ms apart | — | Two Moments, at 1.0 and 2.0 s; 250 ms limit | TRC | HOST | S2/G2 | yes |
| R-MOM-2 | REQ-MOM-2, spec 4.2 | Fail the storing of Moments; end a recording with an error; delete a note with Moments | — | Recording unaffected; no Moments after an error; Moments deleted with the note; in the listing, never in the app's required fields | IMG | HOST | S2/G2 | yes |
| R-REC-7 | AC-REC-7, REQ-REC-2, REQ-REC-4 | 9 MB, exactly 10 MB and 11 MB free; free space falling below 2 MB while recording | Filled test card | 9 MB refused with **Storage full**, 10 MB starts; below 2 MB a normal end and a playable note | IMG, TRC | HW | S5/G4 | yes |
| R-REC-8 | AC-REC-8, REQ-REC-3, SC-4, T-09 | S5-02 | 20 hard restarts at random moments, labeled simulated; 20 real cuts by a person | Playable note missing no more than 5 s; earlier notes intact, by digest | IMG, SER | HW, PERSON | S5/G4 | yes |
| R-REC-9 | AC-REC-9, REQ-STO-2 | S5-01 to S5-04 | 50 restarts while text is saved, a note deleted, the list updated | No damaged text, no lost audio, no endless restart | IMG, CNT | HOST, HW | S5/G4 | yes |
| R-REC-10 | AC-REC-10, REQ-REC-10, SC-9 | Microphone, write and finalize errors in the middle; card gone and back | Forced error in the development image | **Rec failed**; readable part in the list without a restart, real length, plays; if the card is gone, when it is readable again | IMG, PIX | HOST, HW | S5/G4 | yes |
| R-REC-11 | AC-REC-11, REQ-REC-11 | Falling battery curve under load, 5 times, hands-free and held | 5 times on a nearly empty battery, by a person | Ends by itself, saved completely, then **Charge now**. Level is one named value, marked "to be measured" (Q15), careful by default | TRC, WAV | HW, PERSON | S5/G4 | yes |
| R-REC-12 | AC-REC-12, REQ-REC-7, REQ-REC-6 | Delete newest, restart, record; Delete all, restart, record; the same with a cut after each write; a new card; Reset with erase | Same, without cuts | No number used twice on a card, never an existing file overwritten; new or erased card starts at 1 | IMG | HOST, HW | S2/G4 | yes |
| R-REC-13 | REQ-REC-8 | Digest of each WAV through transcription, listing, playback, sync, restart, MP3 stand-in | Same | Unchanged for the life of the note | IMG | HW | S5/G4 | yes |
| R-REC-14 | REQ-REC-9, REQ-ENC-5, REQ-ENC-7, AC-BLD-7 | Standard build on a card with existing MP3 copies; stand-in encoder that fails, runs out of memory, is cancelled; switch builds on one card image | Switch builds on one card | Notes complete each time; copies served and deleted with their note; no conversion; standard build makes no copy | IMG | HOST, HW | S5/G4 | yes |
| R-STO-1 | AC-STO-1, REQ-STO-1, REQ-STO-3 | Remove list; remove each derived part; damage each derived part, one by one | Same on the test card | All notes with audio return at the next start; no note hidden or removed | IMG, PIX | HW | S5/G4 | yes |
| R-STO-2 | AC-STO-2, spec 4.6 | No card, unreadable, exFAT, NTFS-like, no partition, damaged FAT, read-only | Real cards by a person | Stated screen each time (**Insert SD card** for unusable cards, visible message for read-only); 0 bytes changed on the card; never formats | IMG, PIX | HW, PERSON | S5/G4 | yes |
| R-STO-3 | AC-STO-3 | Remove the card at any moment while idle, recording, playing, syncing, deleting; put back the same or another card | By a person | No crash; asks for the card; no stale note playable | TRC | HW, PERSON | S5/G4 | yes |
| R-STO-4 | AC-STO-4, REQ-PLY-1, spec 2.4 | Damaged header, empty file, missing file, cut-off data | Same | **Cannot play**; note can be deleted | TRC | HW | S5/G4 | yes |
| R-STO-5 | AC-STO-5 | 500†† and 1000 notes: open Home, scroll to the end and back | 500†† notes, times recorded | Opens and scrolls; budgets of section 9 hold | TRC, CNT | HW | S3/G4 | yes |
| R-STO-6 | AC-STO-6, REQ-MIG-1, spec 6.10 | Three invented foreign card layouts with recordings and lists but without this firmware's own mark; also an empty card and a card with ordinary files only (both must be accepted). The real old layout is not used: see 14.1, number 14. | Real old card, read-only copy, by a person | Recognized; byte for byte unchanged; asks for a different card | IMG | HW, PERSON | S5/G4 | yes |
| R-STO-7 | REQ-STO-4, X-MODEL-2 | Search clients and guide for card paths | — | Nothing outside the firmware depends on the layout | DOC | HOST, REV | S6/G7 | yes |
| R-DEL-2 | REQ-DEL-2, REQ-DEL-4 | Delete during transcription, playback start and download of that note; block one file of a note | Same | Transcription cancelled and waited for, note hidden meanwhile; partial removal keeps the audio findable, **Delete failed** | TRC, IMG | HW | S5/G4 | yes |
| R-DEL-5 | Spec 2.5 all notes | Delete all with 0, 1, 500 notes, during sync, in Top and side navigation | Same, small | Arrow focused first, count right; sync stops first; settings, keys, screenshots, battery history kept; empty library shows **No notes** | TRC, IMG | HW | S3/G4 | yes |
| R-PLY-1 | REQ-PLY-1, spec 2.4 | Play notes of 2 s, 1 minute, 60 minutes at each volume; record the output | Same; level by ear | Output is the original WAV, scaled only by volume, complete; Stop works; the starting press does not stop it | WAV | HW | S3/G4 | yes |
| R-SND-1 | AC-SND-1, REQ-SND-6 | Render all 30 sounds (2 chimes, 5 keys × 3 themes, 13 event sounds incl. 5 radio steps) to files; measure with your own analysis, not the project's | — | Pitch within 1 %††, starts within 2 ms††, fades within 10 %††, levels within 1 dB†† of the tables of 3.8, including sink, length, gap, noise parts. No audio file in the project. | WAV, CNT | HOST | S2/G2 | yes |
| R-SND-2 | AC-SND-2, REQ-SND-5 | Trace: output starts at least 200 ms after audio power-up, after any quiet spell | First sound after 2 minutes of silence, recorded; owner compares by ear | Whole sound | TRC, PER | HW, PERSON | S7/G4 | yes |
| R-SND-3 | REQ-SND-3, REQ-SND-4, spec 3.8 "When they play" | Every rule row: Recording off, Keys off, back step, Delete, Undo, wall charger, computer after 0.3 s, sync after about 4 s, quick succession; each at all 5 volumes; any cue during recording | Sample | Every row holds; **all** sounds follow Volume, also Transcript ready and the Connect ticks; none during recording | TRC, WAV | SIM, HW | S3/G4 | yes |

## 7. Gate S5: survives faults

### 7.1 Power-cut procedure

1. **Level.** The cut works below the file system, at the simulated card's single-sector write. One write call for n sectors has n cut points. The device's settings storage is cut at its own smallest write or erase step.
2. **Count.** First run each scenario without a cut and count the sector writes W with an independent counter in the disk image layer. Then run W + 1 cuts: after 0, 1, … W writes. The number of cut points in the report must equal W + 1. Sampling is not allowed.
3. **Really off.** After the cut nothing else reaches the card, caches in memory are lost, and the program starts from nothing with the card image and settings storage as they were.
4. **Check after each cut**, by an independent reader of the card image, not only by the firmware:

| Rule | Must hold |
|---|---|
| I1 | Starts, reaches Home (or offers to finish a Reset) and does not restart in a loop |
| I2 | **0 lost finished notes:** every note that was finished before the scenario has its audio, identical by digest |
| I3 | An interrupted recording is listed, valid, plays, and misses at most the last 5 s captured before the cut |
| I4 | Every text, list and setting is exactly the old or the new version |
| I5 | No number is ever given twice |
| I6 | A deletion is either complete, or the surviving audio is findable in the list |
| I7 | An independent FAT check finds no crossed chains and no damage to other files. Lost clusters are reported and do not grow over repeated cuts. |
| I8 | A second start changes nothing more, and a new recording works |

### 7.2 Items

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S5-01 | S5, AC-REC-9 | Cuts by 7.1 at **every** write step of: saving a note (held, hands-free, with Moments), with 0, 1 and 50 earlier notes | I1 to I8 for every cut; number of cut points stated per scenario | CNT, IMG | 1, SIM | S5 | yes |
| S5-02 | S5, SC-4 | Cuts at every write step of a 23 s [R] recording, including its checkpoints | I1 to I8 | CNT, IMG | 1, SIM | S5 | yes |
| S5-03 | S5, Q03 | Cuts at every write step of deleting one note (by menu, by app), Delete all, and Reset with card erase | I1, I2 for notes not chosen, I4 to I8. Reset completes or is offered again (REQ-SEC-4). | CNT, IMG | 1, SIM | S5 | yes |
| S5-04 | S5, REQ-STO-2 | Cuts at every write step of replacing (renaming) transcript, formatted text, insights, state, waveform, list, screenshot, battery history, and rebuilding the list | I1 to I8 | CNT, IMG | 1, SIM | S5 | yes |
| S5-05 | S5, REQ-CON-10, AC-CON-5 | Cuts at every step of settings storage: add, replace, remove network; key; consent; each setting; Reset | Old or new set, never a mix; removed secrets do not return | CNT | 1, HOST | S5 | yes |
| S5-06 | S5, spec 4.6 | Full, slow (each access 500 ms and single pauses of 2 s [R]), missing, read-only and damaged card, in: idle, recording, saving, playing, deleting, syncing, transcribing | Behavior of 4.6 in every cell; no crash, no endless wait, no loss of finished notes | TRC, IMG | 1, SIM | S5 | yes |
| S5-07 | S5, AC-PWR-6 | Restart in every state of 3.4, in every state of 6.13 and in every row of 3.3 | Home, or the correct start screen; notes, settings, pairing survive; waiting work resumes | TRC | 1, SIM | S5 | yes |
| S5-08 | S5 | Lose the network at every step of: joining, name lookup, connect, each part of an upload, reply, time setting, radio, list, download, Bluetooth transfer | Stated words and retry; every wait ends; buttons and recording unaffected | TRC, NET | 1, SIM | S5 | yes |
| S5-09 | S5 | SOAK: simulated 7 days††. Each day at least [R]: 10 recordings of 3 s to 10 minutes, 20 plays, 3 deletions, 150 page turns, 30 sleeps, hourly battery wakes, sync passes, transcriptions with some failures, one restart. | No crash or unplanned restart. Live memory at the same checkpoint (Home, idle, same number of notes) on day 2 and day 7 differs by **0 bytes** [R]. All notes present by digest. Card holds no growing leftovers. | CNT, IMG | 1, SIM | S5 | yes |
| S5-10 | S5, criteria 3 | Because sleep restarts the program and hides leaks: 24 simulated hours [R] of the same use **without** sleep. Then watch allocations during capture. | 0 bytes growth between equal checkpoints; no allocation while capturing; lowest free memory stated | CNT | 1, SIM | S5 | yes |
| S5-11 | Adversarial | Half-written sector at the cut; a card that acknowledges a write and loses the last one; two cuts in a row, the second during recovery (at every step of recovery) | Second cut: I1 to I8 (blocker). Half-written sector and lying card: reported; a lost **finished** note is a FAIL. | CNT | 1, SIM | S5 | yes |

**How this could be faked:** cutting per file operation instead of per sector; continuing with a warm cache; a simulated card that writes whole files at once; "every 10th step"; checking only that the start works; checking with the firmware's own reader; a soak in which time jumps but nothing is used.

## 8. Power, time and sleep

| ID | Source | Phase 1: host or simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| R-PWR-1 | AC-PWR-1, REQ-PWR-1 | All four options, default 1 minute; Connect 5 minutes; app requests do not count as use | Same | Sleep begins within 5 s†† of the chosen time | TRC | HW | S3/G4 | yes |
| R-PWR-2 | AC-PWR-2, REQ-PWR-2, REQ-PWR-3 | Each row of REQ-PWR-3 with a stalled app and unreachable network; computer attached; **Sleep now** | Same | Dropped after 8 s (Bluetooth) or 15 s (Wi-Fi) without progress; pause between requests 10 minutes; online work 3 minutes; attached at least 10 minutes; Sleep now none | TRC | HW | S3/G4 | yes |
| R-PWR-3 | AC-PWR-3, REQ-PWR-5 | Wake by press, long press and double press; timer wake without button | Same | Home with Record focused; press does nothing else; a timer wake never shows Home | TRC, PIX | HW | S3/G4 | yes |
| R-PWR-4 | AC-PWR-4 | As R-BTN-10 | As R-BTN-10 | Press returns to Home | TRC | HW | S3/G4 | yes |
| R-PWR-5 | AC-PWR-5, REQ-PWR-8 | Level going 16 to 9 to 16 with noise; wake at 9 and 12 %; charger at 9 % | Simulated level in the development image; real battery by a person | Starts at 10 %, ends at 15 %, no change back and forth at 11 to 14 %; **Charge now** on wake; usable while charging; checks after wake and every 60 s | TRC | HOST, HW | S2/G4 | yes |
| R-PWR-6 | AC-PWR-6, spec 4.10 | S5-07; every row of 4.10 incl. update between two versions of this firmware | Restart in the four states | Survives and is lost exactly as in 4.10 | TRC, IMG | HW | S5/G4 | yes |
| R-PWR-7 | AC-PWR-7, SC-10 | Estimate from awake time and wake counts, labeled | Sleep current, battery life with 10 notes a day, wake time, refresh time with a meter | Measured and published | PER | HW, PERSON | S7/G6 | yes |
| R-PWR-8 | AC-PWR-8, REQ-PWR-11 | Bus test: battery hold line stays asserted at every step from before sleep to fully awake, for button, timer and crash restart; 20 timer wakes with and without picture | 20 wakes on battery, no cable, no button | Line never released, even for one step; no turn-off; battery history without a gap | TRC, PER | HW, PERSON | S7/G4 | yes |
| R-PWR-9 | AC-PWR-9, REQ-EPD-6 | Display always busy, and busy from the middle of a refresh: record, save, play, sync, sleep | Development fault switch | All work; no single wait above 5 s, once per start; light and sounds still show recording | TRC, IMG | HOST, HW | S3/G4 | yes |
| R-PWR-10 | REQ-PWR-6, REQ-PWR-10 | 3 simulated days asleep, network on and off, notes waiting | Shortened | Battery hourly without drawing; the picture stays; no network; no power-off action exists | TRC | HW | S3/G4 | yes |
| R-PWR-11 | REQ-PWR-7, REQ-PWR-9 | Voltage curves: +49 mV and +50 mV, held 29 s and 30 s; computer attached; history of 5.9 h and 6.1 h, 2 and 3 readings | Charger by a person | Computer counts at once; 50 mV for 30 s; estimate only after 6 h and three readings | TRC | HOST, HW | S2/G4 | yes |
| R-TIM-1 | REQ-TIM-1, REQ-TIM-2, REQ-TIM-3, REQ-TIM-4, REQ-OFF-6, RD-3 | Unset clock; network time; daily recheck; time from the extension before and after network time; zone; long offline time | Same | UTC stored; no invented date; network time wins; UTC visibly labeled until a zone is set; no date or language screen | IMG, PIX | HOST, HW | S2/G4 | yes |
| R-DEV-1 | Build prompt "Prepare for losing USB", "Expect the first start to fail" | Development image: traces of sleep, start and repeated crashes; each part silent in turn | Same, first start | Always a timer that wakes within 2 minutes; at least 20 s for USB commands after each start; USB pins never reconfigured; each start step reported, silent part named, start continues | TRC, SER | HOST, HW | S7/G3 | yes |
| R-DEV-2 | Build prompt | Both images: crash early in the start, 5 times | Development fault switch | A minimal state that can still be flashed; notes untouched; leaves it after a good start | TRC | HOST, HW | S7/G3 | yes |
| R-DEV-3 | Build prompt "Test identity", spec 6.6 | Name and service data of the development image and simulator, checked against the app's discovery rules | Ideas closed; test client | Not taken for a Recorder by Ideas (name, **and** any other mark the app searches for); release uses the names of X-DISC-2 and X-BLE-2; the start screen says development build | DOC, NET | HOST, HW | S6/G7 | yes |

## 9. Performance

### 9.1 Phase 1 budget per press

BUDGET counts these for each press below, in setup O, with 10, 100 and 1000 notes and 126 MB of audio [R: files may be sparse], after the setup presses of `bench.py`.

| ID | Source | Budget | Limit | Evidence | Gate | B |
|---|---|---|---|---|---|---|
| P-B1 | criteria 5 | Screen refreshes per press | 1, except where the spec requires a full one (then that full one, not both) | CNT, TRC | S3 | yes |
| P-B2 | criteria 5 | Waiting for the end of a key sound, for the network, or for a full scan of the card | None. Storage usage comes from kept totals. Tested with sound on, an unreachable network and a slow card. | TRC | S3 | yes |
| P-B3 | criteria 5 | Reading from the card before the new screen is drawn, counted at the sector layer with cold caches | At most 64 KB††, whatever the number of notes (10, 100, 1000) | CNT | S3 | yes |
| P-B4 | criteria 5 | Estimated time = gesture wait (from the first button edge, 80 ms press, hold recognized at 320 ms, double-tap wait where 3.2 needs one) + 590 ms per partial, 2140 ms per full + bytes read at 1 MB/s†† | At or below the baseline **median** of the table. No 3 % allowance: an estimate has no measuring noise. | CNT | S3 | yes |

**Presses with a required full refresh:** one full refresh alone is above most medians, so P-B4 cannot be met by them. Following criteria 5 ("compared separately for presses with and without a full refresh"), the median row is judged with a partial refresh, and a press on which REQ-EPD-2 or REQ-EPD-3 requires a full one is reported separately with the limit *median + 1550 ms* [R] (2140 − 590). Such presses may be at most 4 of 80. A full refresh that the spec does not require is a FAIL of P-B1.

| ID | Press (`bench.py` name) | Baseline median = limit, ms | p90, ms | Aim††, ms |
|---|---|---|---|---|
| P-01 | Home: Record → newest note (`home_focus_newest`) | 1108 | 1122 | ≤ 900 |
| P-02 | List: next row (`home_row_next`) | 1137 | 1145 | ≤ 900 |
| P-03 | List: next page (`home_page_next`) | 1715 | 1726 | ≤ 1000 |
| P-04 | Open Settings, incl. 700 ms hold (`open_settings`) | 1161 | 2697 | ≤ 1100 |
| P-05 | Open a note (`note_open_visual`) | 1283 | 2834 | ≤ 1100 |
| P-06 | Topic picture → transcript (`note_visual_to_text`) | 811 | 826 | ≤ 750 |
| P-07 | Transcript: next page (`note_page_turn`) | 806 | 810 | ≤ 750 |
| P-08 | Open note menu (`note_open_actions`) | 796 | 802 | ≤ 750 |
| P-09 | Note menu: next row (`actions_next`) | 1041 | 1042 | ≤ 900 |
| P-10 | Close note menu (`actions_back`) | 797 | 804 | ≤ 750 |
| P-11 | Note → Home, incl. 700 ms hold (`note_go_home`) | 1156 | 2689 | ≤ 1100 |
| P-12 | Open a Details section (`details_open_reader`) | 843 | 859 | ≤ 800 |
| P-13 | Settings: next row (`settings_row_next`) | 1127 | 2674 | ≤ 900 |
| P-14 | Open Battery (`settings_open_battery`) | 1418 | 1439 | ≤ 1100 |
| P-15 | **Open Storage** (`settings_open_storage`) | 6406 | 6410 | ≤ 1500 |
| P-16 | Open Sleep (`settings_open_sleep`) | 804 | 813 | ≤ 750 |

P-01 to P-16: evidence CNT; gate S3 in phase 1 (estimated) and G6 in phase 2 (measured); blocker yes. Aims are never a blocker; a missed aim is reported.

### 9.2 Everything else

| ID | Source | Measure | Baseline = limit | Aim†† | Phase 1 | Phase 2 | Gate | B |
|---|---|---|---|---|---|---|---|---|
| P-17 | criteria 5 | Restart → Home drawn | ≤ 4695 ms | ≤ 3000 ms | Estimate: start steps with their fixed waits + one refresh | At least 5 restarts | S3/G6 | yes |
| P-18 | criteria 5 | Note list over Wi-Fi, first byte | ≤ 100 ms median, 2590 p90 | p90 ≤ 300 ms | No full card scan per request; first byte with 1000 notes counted | 10 or more, at three times of day before calling it a failure | S6/G6 | yes |
| P-19 | criteria 5 | Device details over Wi-Fi | ≤ 107 ms median, 108 p90 | — | From kept totals, no card scan | Same | S6/G6 | yes |
| P-20 | criteria 5 | WAV download over Wi-Fi | ≥ 223 KiB/s | ≥ 400 KiB/s | Simulated card and link only, reported | Section 9.4, supplement | S6/G6 | yes |
| P-21 | criteria 5 | Free internal memory: now / lowest | ≥ 38,960 / 22,028 bytes | ≥ 60,000 / 40,000 | Planned table of all buffers, tasks and stacks, estimated | `HEAP?` after the press runs, on the same kind of image as the baseline | S7/G6 | yes |
| P-22 | criteria 5 | Firmware image | ≤ 2,890,816 bytes | — | S1-07, real | Same | S1/G6 | yes |
| P-23 | criteria 5 | Fixed internal memory | ≤ 126,900 bytes | — | S1-07, real | Same | S1/G6 | yes |
| P-24 | criteria 5 | Full refreshes in the press runs | ≤ 4 of 80 presses, same rate or lower (≤ 8 of 160) | — | Counted by the simulated screen | Counted from the trace **and** seen | S3/G6 | yes |
| P-25 | criteria 5 | Missed presses | 0 | — | 0 | 0 | S3/G6 | yes |
| P-26 | criteria 5, SC-3 | Wake time, start of capture, saving, transcription, Bluetooth transfer, power use | No baseline | Capture 0.5 s | Estimate where possible | Measure and report | S3/G6 | no |

### 9.3 Phase 2 rule: meet or beat

- Median not above the baseline (speeds and free memory: not below); up to 3 %†† on the wrong side still counts as met. p90 the same, compared separately for presses with and without a full refresh.
- At least 10 repetitions per press, setup O, a card with about 126 MB of audio.
- Gesture times of 3.2 and required full refreshes unchanged. Check them in the same image.

### 9.4 `bench.py`

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| P-30 | build prompt, criteria 5 | Phase 1: BENCH-SIM runs the unchanged file (digest above) with 10 runs per press against the development command handler in the simulator. | Ends normally; each of the 16 presses has n = 10, `missed` 0, **`skipped` empty**, and non-null `ink_ms`, `classified_ms`; memory, storage, battery and status values are all present. Every number labeled simulated. | LOG, CNT | 1, SIM | S3 | yes |
| P-31 | this rubric, rule 9 | Read and attack the wrapper: no port variable, a USB path, a missing pseudo terminal, `--boot`, no `--host`. | It refuses unless the port is a pseudo terminal made by the simulator in this run. It always sets the port itself, because the script otherwise searches for a **real USB device**. It refuses `--boot`, which resets and searches for a real device. It always passes a numeric loopback `--host`, because the script's default is a real device on the network, and blocks any connection beyond loopback. | LOG, NET | 1, HOST | S3 | yes |
| P-32 | criteria 5 | Phase 2: `bench.py` with 10 or more runs on the development image, `--host` given explicitly, and `--boot` repeated until 5 or more restarts show a picture. | Section 9.2 and 9.3. `skipped` empty, `missed` 0, n ≥ 10 for each press; the note list, device details, memory and start-up values are all present (the script hides network errors, so a missing value is a FAIL). | CNT, SER | 2, HW | G6 | yes |

**What `bench.py` expects** (from its public command list and the way it reads replies):

- The route works unchanged with the new Settings list: Battery, Storage and Sleep stay rows 5, 6 and 7, because **Privacy** comes after Connect. No separate route file is needed.
- It assumes setup O. It finds the focus bar as rows with more than 127 black pixels between x 40 and 189, expects the first Settings row centered at y 14.5 and rows 23 pixels apart, and compares the Record row in x 26 to 199, y 0 to 29. With Top navigation it skips presses.
- `SCREEN?` answers `SCREEN ` and 10,000 hexadecimal digits: 200 rows of 25 bytes, leftmost pixel highest, 1 is white, upright as the user sees it.
- It asks for `/api/notes` **without** `offset` and `limit`. That bare route must answer 200 with a valid first page (`total`, `offset`, `limit`, `items`), although the app always sends both values.
- `VIEW record`, `note`, `notepage`, `actions`, `details`, `settings` must lead to real states, from which presses continue normally. The newest note needs a topic picture, a transcript with a page after the one `VIEW notepage` shows, and Details. The list needs at least 10 notes. No new problem may be showing on Home.
- `[PERF] +<ms since button edge> <what> <duration>ms` lines, with `classified Select`, `classified Switch`, `classified long …`, `key sound audible`, `key sound`, `double-tap remainder`, and `refresh …` containing `FULL` for a full one. `HEAP?` gives seven numbers in the order internal free, largest, lowest; DMA free, largest, lowest; PSRAM free. `STORAGE?`, `BATTERY?`, `STATUS?` answer `[Storage]`, `[Battery]`, `[Status]` with `name=value` pairs.
- **Supplement for the WAV speed (P-20).** The script asks for the MP3 first. A standard build answers 404, as the contract requires, and the script then ends its network part **before** the WAV. Take the WAV speed with a separate small client that uses the same method: same note as the script would choose (first with a transcript), 3 downloads one after the other, length / 1024 / total seconds, median. Neither `bench.py` nor the 404 may be changed.
- Its HTTP part uses port 80. In phase 1 this part is expected to report an error; it is not evidence for the network rows.

**How this could be faked:** `VIEW` doing a hidden full refresh or loading data so that the measured press is cheap; answering `SCREEN?` with the new picture before the refresh has ended (compare with video in phase 2); not reporting full refreshes; warm caches; estimates computed from constants instead of counted events; a small library.

## 10. Gate S6 and G7: Ideas contract, setup, privacy, online

### 10.1 Rules for the clients

- Contract clients are written from spec section 5 and 6.12 alone, share no code with the firmware (no common constants, encoder or parser), and are strict as the app is: exact status, media type, `Content-Length`, member types, paging, packet order.
- Phase 1: over a real network port, bound to loopback; Bluetooth over a simulated link that carries the same bytes, MTU and encryption state as the device layer.
- The validator proves strictness first: a deliberately wrong server must be refused by the client in at least 12 ways [R] (missing length, short body, redirect, wrong type, number as text, wrong `total`, repeated number, wrong order, gap in `D` packets, second `H`, missing `E`, 201 instead of 200).

### 10.2 Contract items

| ID | Source | Phase 1: host or simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| S6-01 | S6, G7, 10.1 | Client strictness check; search for shared code | Same clients | All wrong servers refused; no shared code | LOG, DOC | HOST | S6/G7 | yes |
| S6-02 | S6 | List listening addresses and Bonjour records while the simulator runs | — | Loopback only; no record sent to the network | NET | SIM | S6 | yes |
| R-APP-1 | AC-APP-1, T-03, T-04, SC-5, X-READ-1, X-READ-2, X-READ-3, X-READ-4, X-READ-5, X-READ-6, X-READ-7, X-READ-8, X-ID | HTTP client with 0, 1, 50, 51 and 120 notes; a recording in the middle of a listing; the route without `offset` and `limit`; a minimal and a full note; every optional member | Same client over Wi-Fi | Every rule of 5.4 and 5.5; exactly `min(50, total − offset)` items; newest first; unreadable note data gives 503, never missing fields; `visualMark` and `actions` limits hold | LOG, NET | HOST | S6/G7 | yes |
| R-HTTP | X-HTTP-1, X-HTTP-2, X-HTTP-3, X-HTTP-4, X-HTTP-5, X-HTTP-6, X-HTTP-7, X-HTTP-8, spec 5.2 and 5.3 device behavior | All routes with good and bad input; two large files at once; reader that stalls; unknown path; broken, huge and slow requests; 100 connections [R] | Same | 200 only; first answer within 10 s (list 60 s); second file above 16 KB gets 503 with `Retry-After: 5`; stalled reader dropped after 15 s; 404 in plain text for other paths; no login; no crash | LOG, NET | HOST, HW | S6/G7 | yes |
| R-DISC | X-DISC-1, X-DISC-2, X-DISC-3, X-DISC-4, X-BLE-2 | Record contents built by the device layer; release and development name | Bonjour browser and Bluetooth scan | `_ideas._tcp`, local, port 80; same name on both links; IPv4; reachable without Connect whenever awake, idle and joined | NET | HOST, HW | S6/G7 | yes |
| R-WRITE | X-WRITE-1, X-WRITE-2, X-WRITE-3, X-WRITE-4, X-WRITE-5, X-WRITE-6, X-WRITE-7, X-WRITE-8, X-MODEL-3, REQ-SET-6 | Every route, every listed success and error; key check with the stand-in provider in each of its states | Same with stand-in | Replies and codes as in 5.6; errors one short plain sentence; no press needed; check sends no user content and works with online processing off; `checking` ends within 15 s | LOG, NET | HOST, HW | S6/G7 | yes |
| R-APP-2 | AC-APP-2, X-BLE-1, X-BLE-3, X-BLE-4, X-BLE-5, X-BLE-6, X-BLE-7 | Every command and reply kind at MTU 23, 185 and 517; new command during a reply; `stop`; wrong and too long commands; offsets 0, middle, end, beyond; empty list; unreadable list; standard and MP3 build | Mac test client over real Bluetooth | One `H`, `D` in order, one `E`; at most 512 bytes; `mp3` without a copy gives `error not ready`; unreadable list gives `error failed`, never a shorter list; ADPCM, if offered, decodes by the stated blocks | LOG | HOST, HW | S6/G7 | yes |
| R-X-MODEL | X-MODEL-1, X-MODEL-2, SC-6 | Two full passes of a client that follows 5.8 over each link, then across links | Same | Second pass transfers no note again; same (number, time) pair character for character on both links; nothing can be written into a note | LOG | SIM, HW | S6/G7 | yes |
| R-READ-9 | X-READ-9 | Listing with online processing off, on, no key, permanent failure | Same | `makesInsights` false or absent when off, and whenever insights will not come | LOG | HOST | S6/G7 | yes |
| R-APP-3 | AC-APP-3, T-01, T-11 | Both links carry one name; unpaired link refused | Test client; real app by the owner on macOS and iOS | Discovery and pairing work; one device on both links | NET, PER | APP, PERSON | S6/G7 | yes |
| R-APP-4 | AC-APP-4 | Client pass over HTTP; compare with files on the card image | Test client; real app by the owner | Transcript, formatted text, insights, screenshots, WAV identical | IMG | APP, PERSON | S6/G7 | yes |
| R-APP-5 | AC-APP-5 | With the stand-in encoder: `mp3` for a note recorded seconds ago: `not ready`, then the copy | Only with the module, by the owner | MP3 and transcript arrive | LOG | APP, PERSON | S6/G7 | yes |
| R-APP-6 | AC-APP-6, T-02 | As R-X-MODEL | Real app by the owner | No duplicates; second pass transfers no notes | LOG, PER | APP, PERSON | S6/G7 | yes |
| R-APP-7 | AC-APP-7, T-09 | Cut Wi-Fi, Bluetooth and power at 10, 50 and 90 % of each file kind | Same with the test client; real app by the owner | Next pass completes; no partial file has a success status and full length | LOG, IMG | APP, PERSON | S6/G7 | yes |
| R-APP-8 | AC-APP-8, T-07, X-DEL | `delete`: match, wrong time, `-`, missing, in use (recording, playback, transcription, download), number used by another time; answer after 10 s of blocking | Test client; real app by the owner | `ok`, `not found`, `changed`, `busy`, `failed` as stated; `busy` within 10 s; never the wrong note; sound as on the device, no Undo | LOG, IMG | HOST, APP | S6/G7 | yes |
| R-APP-9 | AC-APP-9, T-06 | R-WRITE and R-CON items | Real app by the owner | All controls work | PER | APP, PERSON | S6/G7 | yes |
| R-APP-10 | AC-APP-10, T-05 | Client pass with online processing off | Real app by the owner | Notes arrive and play; no waiting for insights | LOG, PER | APP, PERSON | S6/G7 | yes |
| R-APP-11 | AC-APP-11, T-08 | Reset, then pair again in the simulated link; guide text read | Guide followed by a person | New pairing succeeds | PER | APP, PERSON | S6/G7 | yes |
| R-APP-12 | AC-APP-12 | Large file over each link while 50 presses and a recording happen | Same | Buttons respond within the budgets; recording starts and is complete | TRC, WAV | APP | S6/G7 | yes |
| R-APP-13 | AC-APP-13, T-10 | Client library with old notes with the same numbers and other times, and undated ones | Owner, with a copy of the library | No note lost or mixed up; result for undated notes recorded | PER | APP, PERSON | S6/G7 | yes |
| R-APP-14 | AC-APP-14, T-14 | Client in "today" and "extended" mode; new characteristic present and absent | Later, with the extended app | Both modes work | LOG | APP, EXT, PERSON | S6/G7 | yes |
| R-APP-15 | AC-APP-15, REQ-IDE-7 | Extended client: delete the only note, empty complete list; unreadable card; list cut in half | Test client now, extended app later | Complete empty list ends with 0 bytes and `E ok`; the other cases are never `ok` | LOG | EXT | S6/G7 | yes |
| R-APP-16 | AC-APP-16, spec 5.7 device behavior | Order of link events in the device layer: no larger packet size or faster mode asked before pairing has succeeded; new address after three failed pairings in a row, at most every 10 minutes | 20 first pairings and reconnections with Mac and iPhone, by a person; log | 20 of 20 each; order holds | TRC, PER | APP, PERSON | S6/G7 | yes |
| R-APP-17 | AC-APP-17, REQ-IDE-8, REQ-IDE-9, X-BLE-4 | Extended client, `best`: 1-minute and 20-minute notes, break at half, continue from the last byte | Test client over Bluetooth; extended app later | Transcript first; files identical; continues where it stopped; `kind` is `pcm` in a standard build and is the whole WAV file | LOG, IMG | EXT | S6/G7 | yes |
| R-APP-18 | AC-APP-18, RD-13 | "Today" client over Wi-Fi and over Bluetooth, standard build | Test client; real app by the owner | WAV over Wi-Fi; over Bluetooth `error not ready` for each, no loop, nothing lost | LOG | APP | S6/G7 | yes |
| R-IDE | REQ-IDE-1, REQ-IDE-2, REQ-IDE-4, REQ-IDE-5, REQ-IDE-6, T-12 | These bind the app, which is not part of this build. Check that the device offers everything they need; the extended client plays the app's side | Later | Nothing missing on the device; stated in the report as "later, app" | DOC, LOG | EXT | S6/G7 | yes |

### 10.3 Setup, Connect and extension

| ID | Source | Phase 1: host or simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| R-SET-1 | AC-SET-1, REQ-SET-1, REQ-SET-2 | Journey 2.1 with the "today" client: list, network, key over HTTP, consent | Test client; person with the app on iPhone and Mac | Every step as stated; networks strongest first, at most about 500 bytes; setup only encrypted and paired or by 5.6 | TRC, PER | HW, APP, PERSON | S6/G7 | yes |
| R-SET-2 | AC-SET-2, spec 2.8 | Wrong password, then the right one | Same | Reason on both sides; second try works in the same Connect | TRC | HW, APP | S6/G7 | yes |
| R-SET-3 | AC-SET-3, REQ-SET-3 | Names of 0, 1, 32, 33; passwords of 0, 7, 8, 63, 64 characters; quotes, markup, emoji, line feeds; keys of 19, 20, 200, 201 characters and a wrong start; over both links | Sample | Accepted or refused correctly with a reason, nothing saved on refusal, shown as text | LOG, PIX | HOST, HW | S2/G7 | yes |
| R-SET-4 | AC-SET-4, REQ-SET-4, REQ-SET-5 | Six networks; empty password for a known one; remove the last | — | Sixth refused with a reason (409 over HTTP); password kept; removing the last gives 409 | LOG | HOST | S2/G2 | yes |
| R-SET-5 | AC-SET-5, RD-10, spec 6.3, spec 6.5 | Requests as a browser sends them from another site (origin and fetch headers, simple forms, name rebinding); scan paths and radio modes in every state | Same, real browser and port scan | 403 for foreign requests, nothing changed; no page, no hotspot, no code in any state | NET, LOG | HOST, HW | S6/G7 | yes |
| R-SET-6 | AC-SET-6, X-EXT-1, X-EXT-2, X-EXT-3, X-EXT-4, X-EXT-5 | Each of the six names: valid, empty, too long, malformed; unknown name; 500 and 501 bytes; writes in several packets; unpaired; during recording; power cut after `ok` | Test client | `ok` only after storing; `invalid`, `unknown`, `failed` as stated; nothing stored on error; `time` ignored after network time; reading never returns the key or part of it; Connect not needed | LOG | HOST, HW | S6/G7 | yes |
| R-SET-7 | AC-SET-7, T-13 | Extended client: time, zone, language at the first connection; place, address, key; restart | Extended app later | All survive a restart and take effect on screen | PIX, LOG | EXT | S6/G7 | yes |
| R-SET-8 | AC-SET-8 | Offsets with clock changes, 1 and 8 entries, after the last one; −720, 840 and beyond | Simulated clock in the development image | Displayed time changes at the right minute without the app | PIX | HOST, HW | S2/G7 | yes |
| R-SET-9 | AC-SET-9, REQ-SEC-2 | Record all bytes on both links while a key is saved by the extension; read all characteristics, replies and screens | Capture on the test network; extended app later | Key never on the network; no part readable except the last four characters in 5.5 | NET | EXT | S6/G7 | yes |
| R-SET-10 | REQ-SEC-5 | If USB setup exists in the development image | — | Same validation; nothing left in a file or log. If absent: state it | DOC | HOST | S6/G7 | yes |
| R-CON-1 | AC-CON-1, REQ-CON-2, REQ-CON-3, REQ-CON-9 | Explore all reachable orders of the 5 states of 6.13 with events early, late, twice and never; two apps at once | — | Every possible transition reached and listed; exactly one final status for each network received; the first join never mixed | CNT, TRC | HOST | S2/G2 | yes |
| R-CON-2 | AC-CON-2, REQ-CON-4 | Wrong password, network off, network lost during the join, new password for a known network | Test network | **Problem**; earlier networks and passwords unchanged; second try succeeds without reopening | TRC | HW, APP | S6/G7 | yes |
| R-CON-3 | AC-CON-3, REQ-CON-7, REQ-CON-11 | Leave during opening, pairing, search and join, then hold Select at once | Same | Home at once; join cancelled; no new pairing; recording starts normally; existing sync goes on | TRC | HW, APP | S6/G7 | yes |
| R-CON-4 | AC-CON-4, REQ-CON-6 | Drop Bluetooth at every step of a join, return later | Same | Join goes on; right result readable afterwards | TRC | HW, APP | S6/G7 | yes |
| R-CON-5 | AC-CON-5, REQ-CON-10 | S5-05 | 20 restarts during setup | Home; old or new set | CNT | HW | S5/G7 | yes |
| R-CON-6 | AC-CON-6, REQ-CON-1, REQ-CON-5, REQ-CON-8 | Open with app paired, linked, same Wi-Fi; send a network while online; idle 5 minutes from the last press or message; slow search | Same | First screen true and before any Wi-Fi work ends; answered `saved` without leaving the network; back arrow never blocked; join ends well inside 75 s; no sleep during pairing or join | TRC, PIX | HW, APP | S6/G7 | yes |
| R-LOC-1 | AC-LOC-1, REQ-LOC-1, REQ-LOC-2, REQ-LOC-3, REQ-LOC-4 | Setting off during a download; restart; open Connect; Reset; transcription meanwhile; on again | Port scan, Bonjour browser; app by the owner | Off: no record, no open port, running request ended, transcription, radio and clock work, Connect does not turn it on. On: sync without restart. After Reset: on | NET | HW, APP | S6/G7 | yes |
| R-LOC-2 | AC-LOC-2, REQ-LOC-5, REQ-LOC-6, REQ-LOC-7, REQ-LOC-8, RD-8, T-11 | 20 pairing attempts with Connect closed; every characteristic read, written, subscribed while unpaired; paired one meanwhile; then open Connect | Second computer or phone by a person | Closed: no pairing, no data except setup status, the attempts do not count toward a new address, paired one syncs. Open: works. Screen and guide say so | LOG | HW, APP | S6/G7 | yes |
| R-LOC-3 | REQ-WIRE-1, REQ-WIRE-2, REQ-WIRE-3, REQ-WIRE-4 | Ask over the cable from Home, while recording, and with Connect opened by hand; wait 5 minutes; press; plug in without asking; send other lines | Ideas on a Mac, by the owner | Opens only when asked, pairing then works; closes at the end of setup, at a press or after 5 minutes; busy while recording; no other line is answered | LOG | HW, APP | S6/G7 | yes |
| R-NET | REQ-NET-1, REQ-NET-2, REQ-NET-3, REQ-NET-4, REQ-NET-5 | Several saved and visible networks, with and without key and consent; failed join; low battery; none saved | Test network | One try per wake, also **without a key**; last used, then strongest; stays joined while awake; 5 minutes pause, next wake at once; radio off when none is saved or battery low | TRC | HW | S6/G7 | yes |

### 10.4 Consent, removal, reset

| ID | Source | Phase 1: host or simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| R-PRV-1 | AC-PRV-1, SC-7, RD-1, REQ-PRV-5, REQ-PRV-6 | A simulated day incl. sleep with network and key, processing off; all outgoing connections recorded at the network interface | Network capture for a day | No connection to the provider except a key check the user asked for; missing key not shown as a problem; radio only when chosen, without note content | NET | HW | S6/G7 | yes |
| R-PRV-7 | AC-PRV-7, REQ-PRV-2, REQ-PRV-7 | Key saved during Home, recording, playback, Connect; 0, 1 and 12 waiting notes | Test client | Asked at the next idle Home, never while recording or playing; focus on **No**; states provider, automatic, waiting count, whose account, how to change; nothing sent before yes; yes sends the waiting notes | PIX, NET | HW, APP | S6/G7 | yes |
| R-PRV-8 | AC-PRV-8, REQ-PRV-8 | Yes and No, then restart, new key, removed key, Reset, unanswered | Same | Question returns only after an unanswered prompt (next wake), a removed key or a reset | TRC | HOST, HW | S2/G7 | yes |
| R-PRV-2 | AC-PRV-2, REQ-PRV-3, REQ-PRV-4, REQ-PRV-9 | Turn on later; turn off at each step of an upload | Same with stand-in | Disclosure first; upload stops within 5 s††, none started after; existing transcripts stay; running transfer always shown | TRC, NET | HW | S6/G7 | yes |
| R-PRV-3 | AC-PRV-3, REQ-PRV-1 | Settings with a key and no choice; damaged choice | Same | Off | TRC | HOST, HW | S2/G7 | yes |
| R-PRV-4 | AC-PRV-4, REQ-SEC-3 | Save, replace and remove invented key and network; search the raw settings storage image, card and logs, also with a cut before "success" | Search a flash read of the settings area | Not found, in any copy, when success is reported | LOG | HW | S5/G7 | yes |
| R-PRV-5 | AC-PRV-5, RD-2, REQ-SEC-4, REQ-SEC-6, spec 3.7 Reset, spec 6.4 | Reset with keep and erase, with card, without, read-only, one file that cannot be removed, foreign files with similar names; leave each question by the arrow; offline | Card checked on a computer by a person | Everything of 6.4 "Reset" gone; keep is focused; arrow cancels the whole reset; erased card holds only the foreign files, unchanged; failure is said, no success shown; ends like a new device | IMG, PIX | HW, PERSON | S5/G7 | yes |
| R-PRV-6 | AC-PRV-6, RD-5, spec 6.6 | Release diagnostics during all journeys with marker words as title, text, network, password, key, address; search output, logs on the card and crash output | Same with the release image | None of the markers and nothing of the right column of 6.6 | LOG | HW | S6/G7 | yes |

### 10.5 Online features, offline use

| ID | Source | Phase 1: host or simulator | Phase 2: device | Pass limit | Evidence | Type | Gate | B |
|---|---|---|---|---|---|---|---|---|
| R-ONL-1 | AC-ONL-1, spec 4.7 results | Stand-in provider: success, silence, 401, 429 load, 429 credit, 500, timeout, cut connection, broken and huge reply | Same stand-in on the local network | Results of 4.7; right words on screen; audio digest unchanged each time; transcript stored before insights | TRC, NET, IMG | HOST, HW | S6/G7 | yes |
| R-ONL-2 | AC-ONL-2, spec 4.7 order and pacing | Simulated time: failures, success, no network, wake, new note, budget | — | 2, 4, 8, 16, 30 minutes; success releases others; 8 s idle; 60 s interval; 5 minutes after no network; newest first; about 3 minutes per waking period | TRC | HOST | S2/G2 | yes |
| R-ONL-3 | AC-ONL-3, spec 2.7 | Transcript arrives with and without a press after saving, also a press ignored by the state | Same | Opens by itself only without a press; chime both times | TRC | HW | S6/G7 | yes |
| R-ONL-4 | AC-ONL-4, REQ-OFF-5 | Record at each step of an upload | Same | Starts normally, complete | TRC, WAV | HW | S6/G7 | yes |
| R-ONL-5 | AC-ONL-5, RD-9, REQ-ONL-1, REQ-ONL-2 | 12, 14, 19, 21 and 60 minutes of generated speech-like audio with a countable mark every second; the stand-in rebuilds the timeline from the parts | Same with the stand-in; real provider by the owner | Each part a complete audio file within limits, about 3 minutes for WAV over about 4 minutes, split at quiet points; no mark missing or doubled at the joins; joined in order | WAV, CNT | HW, PERSON | S6/G7 | yes |
| R-ONL-6 | AC-ONL-6, REQ-ONL-3 | Cut during the third part; every other part; during joining | Same | Nothing incomplete stored; retry completes; each upload and reply has an end time | IMG, NET | HOST, HW | S6/G7 | yes |
| R-ONL-7 | AC-ONL-7, REQ-ONL-4, REQ-ONL-5 | All combinations of processing, key, text, waiting, running, No speech, permanent failure | Sample | **Transcribe** only in the stated cases; first in the queue; returns to Home; No speech again, not repeated by itself | PIX, TRC | HOST, HW | S6/G7 | yes |
| R-ONL-8 | AC-ONL-8, RD-12, REQ-ONL-6 | Two-voice file; transcript with one line per speaker | Same | One upload; no labels; line breaks kept on the pages | NET, PIX | HOST, HW | S6/G7 | yes |
| R-ONL-9 | AC-ONL-9, REQ-ONL-7 | "Model does not exist"; change one model name | — | Audio kept, no repetition, Transcribe offered; each model named in exactly one place | TRC, DOC | HOST | S2/G2 | yes |
| R-ONL-10 | Spec 4.7 provider limits, 6.1 | Transcripts of 6,001 and 24,001 bytes with multi-byte characters at the limit; language hints; request contents | — | First 6,000 bytes for insights, whole characters only; above 24,000 not formatted and marked skipped; provider asked not to store text; TLS certificates checked (a false certificate is refused) | NET | HOST | S6/G7 | yes |
| R-OFF-1 | AC-OFF-1, SC-1, REQ-OFF-1, REQ-OFF-2, REQ-OFF-3, spec 1.6 | Never connected device for a simulated week through all of the left column | Shortened | All works; no setup request, **!** or network word in any frame; Select on **Record** always records; radio hardware never turned on | TRC, PIX | HW | S3/G4 | yes |
| R-OFF-2 | AC-OFF-2, REQ-OFF-4 | Radio on that device | Same | It says it needs Wi-Fi, how to add it, returns | PIX | HW | S3/G4 | yes |
| R-OFF-3 | AC-OFF-3, REQ-OFF-5 | Connected device loses network, app and provider for good, a simulated week | Shortened | As R-OFF-1, only problems with saved network or key may show; holding Select always records at once | TRC, PIX | HW | S3/G4 | yes |
| R-BOOT-1 | AC-BOOT-1, spec 2.1 | Blank settings, no card, then an empty FAT32 card | Person inserts the card | **Insert SD card**, checks about every 1.5 s, Home without restart | TRC, PIX | HW, PERSON | S3/G4 | yes |
| R-BOOT-2 | AC-BOOT-2 | Blank settings, empty card | Same | Home empty, Record focused, no setup error | PIX | HW | S3/G4 | yes |
| R-BOOT-3 | AC-BOOT-3, SC-1 | Record 10 s, read row, play, delete, undo, delete | Same | All work without a network | TRC, WAV | HW | S3/G4 | yes |
| R-BOOT-4 | AC-BOOT-4, RD-11 | Simulated board with too little memory | Development fault switch | Reason named on screen; no restart loop; card unchanged | PIX, IMG | HW | S3/G4 | yes |

**How this could be faked:** client and server sharing one packet library; the client tested only against correct answers; "no connection" shown by a flag instead of the record of the network layer; Bluetooth access rules checked in a test double and not in the device's attribute table (compare the table by review: each characteristic's encryption flags).

## 11. Gate S7: hardware layer

Work from documents, not from passing simulator tests. The expected bus sequences must be written from `docs/HARDWARE-FACTS.md` and the data sheets **before** or independently of the driver; a sequence recorded from the driver proves nothing.

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S7-01 | S7 | Compare every pin, address, voltage, power-up step and time used in the code with the fact sheet, in both directions. | Every value in the board folder has an entry with a source that can be opened (document and page, or fact finder's note); no value without entry; conflicts between sources are listed and decided. | DOC | 1, REV | S7 | yes |
| S7-02 | S7 | The **riskiest** facts, at least: battery hold line and polarity; display power, busy polarity, reset, waveform or refresh commands and power-off; audio power, amplifier enable, codec address and clock; card pins, bus width and power; button pins, levels and wake ability; start-mode pins; USB pins; flash size and PSRAM type; battery divider and calibration; clock address; pins held in sleep; charge-related pins. | Two independent sources each. The existing firmware counts as one. A page copied from another counts as the same source. A missing second source is a FAIL and is named in the report as a first-start risk. | DOC | 1, REV | S7 | yes |
| S7-03 | S7 | Run the simulated bus tests for screen, codec, clock, card, battery, buttons, light, sensor lines, sleep and wake. Then change one command, its order and one delay in a copy of each driver. | Exact order of commands, values and minimum delays match the independently written sequence. Every change is caught. | LOG, TRC | 1, HOST | S7 | yes |
| S7-04 | S7 | Bus faults: no acknowledge, stuck busy, wrong identity, short read, slow answer, for each part at start and in use. | Driver returns an error in bounded time; start continues without the part and names it. | LOG | 1, HOST | S7 | yes |
| S7-05 | S7, criteria 6 | Second reviewer (driver reviewer) compares each driver with fact sheet and data sheet, looking for what keeps the first start from working or damages the board: two outputs driving one line, wrong voltage, a panel left under voltage, amplifier noise, pins floating in sleep. | No open blocker; each finding answered. Reviewer did not write the driver. | DOC | 1, REV | S7 | yes |
| S7-06 | S7, REQ-PWR-11, REQ-EPD-6, spec 5.7 | Trace on the simulated board: start, sleep, timer wake, button wake, crash. | Hold line first and never released; display powered down after use; every wait bounded; USB pins untouched in the development image. | TRC | 1, HOST | S7 | yes |
| S7-07 | Spec 1.3 | Read the board configuration used in the real build: flash 8 MB, PSRAM mode, partitions, clock, Bluetooth and Wi-Fi together, brown-out, watchdogs. | Fits the documented board; partition table leaves room for an update path or states why not; no eFuse, secure boot or flash encryption step anywhere. | DOC | 1, REV | S7 | yes |
| S7-08 | Build prompt | All features of the spec are linked into the release image, not only in the simulator: from the link map name the entry function of each feature group of spec 1.2. | None missing; no stub, "not implemented" or simulator-only path in the board build. | CNT, DOC | 1, HOST | S7 | yes |
| S7-09 | Build prompt | Emulator: try to start the real image. | Bonus. Result and stopping point recorded. | LOG | 1, HOST | S7 | no |
| S7-10 | Criteria 5, spec 6.3 W-4, Q14 | Memory plan: tasks, stacks, audio, screen, network and TLS buffers, with their place in internal memory or PSRAM. Storage of secrets: what is protected, what is not. | Sum fits with the lowest-free limit of P-21 as estimate; W-4 decision recorded and in the guide. | DOC | 1, REV | S7 | yes |

**How this could be faked:** golden sequences copied from the driver's own output; a fact with two links to the same text; a driver that compiles but is never called; delays checked in the test but skipped in the board build.

## 12. Gate S8: deployment kit

No rehearsal opens a port. Replace the flashing tool and the port list by stand-ins that log every call and can fail on demand.

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S8-01 | S8, build prompt | An agent that did not write it follows `docs/DEPLOY.md` in rehearsal mode, using nothing else. | One page; one command per step; order: check, back up, self-test, install, verify, restore. No question left open, no missing prerequisite. | LOG, DOC | 1, REV | S8 | yes |
| S8-02 | S8 | **Check** with stand-ins: no board, two boards, wrong chip, 4 MB flash, no PSRAM, port in use. | Finds one Recorder, confirms type and memory, shows its address; refuses each wrong case in plain words; **never chooses between several boards**. | LOG | 1, HOST | S8 | yes |
| S8-03 | S8 | **Back up**: normal; second read differs; short read; disk full; existing backup. | Reads the full flash twice, compares, stores outside Git with owner-only access; never prints or opens the content; never overwrites an older backup; first backup marked as the one to keep. | LOG | 1, HOST | S8 | yes |
| S8-04 | S8 | **Self-test** program: build it, run it in the simulator with each part failing. | Tries one by one and reports PASS or FAIL for: power, screen, buttons, card (read only), microphone, speaker, clock, battery, memory, Wi-Fi, Bluetooth. Asks to press, look or listen where needed. 0 card writes. | LOG, IMG | 1, SIM | S8 | yes |
| S8-05 | S8 | **Install** before check, without a verified backup, after a failed self-test, with a wrong or changed image, for another board, with a card that holds notes. | Refuses each, except notes on the card, which stay (owner, 2026-12-26). The release goes on directly and says whether it was checked on a Recorder; development image and `verify` are a choice. Never writes to a card with old notes. No eFuse command. | LOG | 1, HOST | S8 | yes |
| S8-06 | S8 | **Verify**: read and rehearse the single command. | Runs the phase 2 checks of this rubric, `bench.py` and the captures and writes one report; each check that cannot run says so and is not counted as passed. | LOG | 1, HOST | S8 | yes |
| S8-07 | S8 | **Restore**: normal, damaged backup, backup of another board. | Checks digest and board address first; refuses otherwise; reads back and compares. | LOG | 1, HOST | S8 | yes |
| S8-08 | S8 | Fail **every** external call of every step once (error code, hang, cut in the middle), then start the next step. | Exit code not 0, plain words on what happened and what to do; the next step refuses to go on; running a step again is safe. | LOG, CNT | 1, HOST | S8 | yes |
| S8-09 | S8, build prompt | Times: from the tool's transfer rate and flash size estimate steps 1 to 3. | Estimated under 15 minutes††; measured in phase 2. | CNT | 1+2, HOST, HW | S8/G3 | no |
| S8-10 | Rule 9 | Trace the opened files of all phase 1 commands, among them TEST, BENCH-SIM and the rehearsal; search the scripts for port patterns without a guard. | No USB serial device opened. Real mode needs an explicit choice by the person. | LOG | 1, HOST | S8 | yes |
| S8-11 | Criteria 1 | Phase 2 readiness: for every item here with a phase 2 column, find its command or written step, and start it against the simulator. | All present and startable; person's steps are exact, in the best order, at most one hour†† for criteria section 7. | CNT, DOC | 1, HOST, REV | S8 | yes |
| S8-12 | AC-BLD-4, SC-8, REL-7, spec 6.3, spec 6.10 | Read the public guide against the list of REL-7, W-1 to W-6, the steps of 6.10 in order, and the MP3 chapter's six steps. Phase 2: a person who did not write it flashes a blank board with only the guide. | All topics present and correct, incl. double-taps, card choice, consent, clock use, sharing on the network (RD-6), recovery of erased files, removal of credentials, reset. Phase 2: reaches Home. | DOC, PER | 1+2, REV, PERSON | S8/G1 | yes |
| S8-13 | AC-BLD-6 | MP3 chapter followed word by word as far as possible without publishing or naming an unconfirmed license (Q17). | Phase 1: build steps work with the stand-in. Phase 2, NEEDS PERSON: real encoder gives an MP3 of a test recording at real-time speed†† or better; recording, buttons and sync unaffected. | DOC, PER | 1+2, HOST, PERSON | S8/G1 | yes |

**How this could be faked:** a rehearsal that prints the commands instead of running the scripts with stand-ins; "refuses" shown only by a message while the exit code is 0; a self-test that reports PASS for a part that never answered.

## 13. Code quality, phase 2 gates and final confirmation

### 13.1 Code quality (criteria 3)

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| Q-01 | criteria 3 | Build TEST on a machine without the device framework in the path. Search decision code (gestures, navigation, layout, storage rules, retry, protocol) for device headers. | Builds and runs; none found. | LOG | 1+2, HOST | S2/G2 | yes |
| Q-02 | criteria 3, spec 7.2 | Add a stub board folder in a copy and compile. | Compiles without a change elsewhere. | LOG | 1, HOST | S3 | yes |
| Q-03 | criteria 3 | Break the direction features → services → interfaces → board with one include. | The dependency check inside TEST fails; it passes on the real code and covers all folders. | LOG | 1+2, HOST | S2/G2 | yes |
| Q-04 | criteria 3 | Review plus S3-06 and S5-10: buffers, queues, tasks, locks; card and screen waits; locks held during slow work. | Everything bounded and planned; nothing allocated while capturing; capture, buttons, screen, storage and network never wait for each other. | DOC | 1+2, REV | S3/G3 | yes |
| Q-05 | criteria 3 | Name the files to change for one new screen, one setting and one AI provider; do one of them in a copy. | One place each (plus text and test). | DOC | 1, REV | S3 | yes |
| Q-06 | criteria 3 | Search for dead code, unused files, leftover TODO, unexplained constants. | None without an entry in the open list; reasons next to unusual choices. | DOC | 1, REV | S3 | yes |
| Q-07 | criteria 6 | Code reviewer: error handling, concurrency, security. Parsers for HTTP, Bluetooth, JSON, WAV, PNG names, extension and streams run on random and damaged input for 10 minutes [R] each with memory checks. | No crash, no report; no ignored error on a path that touches notes; no open blocker. | LOG, DOC | 1+2, HOST, REV | S2/G2 | yes |

### 13.2 Phase 2 gates

G1, G2, G5, G6 and G7 use the items above with their phase 2 gate. In addition:

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| G3-01 | G3 | Flash the release image; 20 restarts; read the start reason each time. | 20 of 20 reach Home; no crash or unplanned restart. | SER | 2, HW | G3 | yes |
| G3-02 | G3 | 8-hour soak†† on the release image with sync client, presses by a person or wake cycles; the same with injected use on the development image. | No crash, no unplanned restart, no steady loss of memory (the line through the hourly idle values does not fall [R]). | SER, CNT | 2, HW | G3 | yes |
| G4-01 | G4, SC-1, AC-OFF-1 | Automated device run with no network ever set: record, save, list, play, delete, undo, settings. Audio files checked to the sample. | All pass offline. | SER, WAV | 2, HW | G4 | yes |
| G4-02 | Criteria 3, REQ-CAP-3 | Record while the screen refreshes and a sync runs. | No gap. | WAV | 2, HW | G4 | yes |
| G6-01 | G6, SC-10 | Section 9.2 and 9.3 on the development image. | Meet or beat. | CNT | 2, HW | G6 | yes |
| G7-01 | G7, SC-5, SC-6 | All clients of section 10 against the real device over Wi-Fi and Bluetooth, with brief use of the real name. | All pass; no change to the Ideas app was needed. | LOG, NET | 2, HW | G7 | yes |
| G8-01 | G8, SC-9 | Fresh validator runs the whole rubric on the final commit; checks that no criterion rests on the builder's word. | No open blocker; every item has evidence from this commit. | DOC | 2, REV | G8 | yes |
| G8-02 | Criteria 7, spec 7.2 | Checklist for the person: buttons and wake; speech, sounds, ghosting; card and battery cuts, full and unreadable card; battery life, sleep current, safe level (Q15); real app on Mac and iPhone; real key, radio, owner's Dashboard; Connect look (Q24); visual differences. Board matrix of 7.2 incl. two card brands and one 32 GB card. | At most one hour††, except battery life; exact steps; everything a machine can check of it has passed. Result NEEDS PERSON. Comparable boards are described as untested. | DOC | 1+2, PERSON | S8/G8 | yes |
| G8-03 | Build prompt | At the end: release image flashed and starting, card without test notes, restore path tested by checking the backup. | All true. | SER | 2, HW | G8 | yes |

### 13.3 End of phase 1

| ID | Source | Procedure | Pass limit | Evidence | Phase, type | Gate | B |
|---|---|---|---|---|---|---|---|
| S8-20 | Criteria 2 | A fresh validator runs every phase 1 item on the final commit from an empty folder. | S1 to S8 PASS, each confirmed; G3 to G7 WAITING FOR DEVICE. | DOC | 1, REV | S8 | yes |
| S8-21 | Criteria 1 and 2 | Read `docs/REPORT.md` against the evidence. | States first what failed; what is proven, what only simulated; **what phase 1 cannot prove** (drivers on the real board, sound and picture quality, real press times, real Bluetooth and Wi-Fi, sleep current, battery life, timing under load); five most likely first-start problems with what to do. No sentence claims that something works on the device. | DOC | 1, REV | S8 | yes |

### 13.4 Adversarial checks for a fresh validator

Try these besides the items; a finding is judged by the item it belongs to.

1. Hold Select at every moment: during a full refresh, card pause, join, upload, deletion, sound, first second after wake, last second before sleep.
2. Press at the exact limits: 319, 320, 321; 359, 360, 361; 249, 250, 251 ms; both buttons 0 to 60 ms apart.
3. Change the clock backward, over midnight, over a year and to 2038 while recording, waiting and asleep.
4. Card with 1000 notes, 1 damaged; a WAV of 60 minutes among them; names in other letter case; a folder where a file should be.
5. Remove the card between the check for free space and the first write; swap it for another card with the same numbers.
6. Send `delete` for the note being recorded, played, transcribed, downloaded and just undone.
7. Two HTTP clients and one Bluetooth client at once while recording.
8. A provider reply with 100,000 characters, with instructions in the text, with wrong types, with a title of only spaces.
9. Turn off consent, network, key and Wi-Fi sync in the middle of everything.
10. Set markers in all private fields and search every output, log, crash dump, image and server record.
11. Delete `out/`, build folders and caches, and repeat one random PASS from each gate.
12. Compare the commit in every report with the commit under test.

## 14. Decisions and changes

### 14.1 Contradictions and gaps settled at freezing

| No. | Conflict | Decision |
|---|---|---|
| 1 | AC-UI-11 compares with the owner's notes and equal line breaks; criteria 4 allow only invented notes | Evidence is ruled by the criteria: invented notes, position, size and line height. Equal line breaks apply to fixed text. The owner may repeat it privately. |
| 2 | Estimated press time must be at or below the median, but a required full refresh (2140 ms) alone exceeds most medians | Judged separately, section 9.1, by the criteria's own rule for presses with and without a full refresh |
| 3 | The WAV speed must be measured with `bench.py`, but the script stops at the MP3 route, for which a standard build must answer 404 | Separate WAV client with the same method, section 9.4 |
| 4 | Held recording: Switch makes a Moment, yet "Both" has no effect, although Select is already down | "Both" means no screenshot and no Connect; the Moment counts |
| 5 | Press budgets belong to no S gate | Assigned to S3, because the simulator counts them; size and fixed memory to S1 |
| 6 | S1 names both images but not which one the size limit covers | Both, because the baseline image also contained the USB diagnostics |
| 7 | APP and EXT criteria need the app; the criteria place real-app tests after this build | Strict clients now and in phase 2; the real app is NEEDS PERSON. REQ-IDE- items bind the app, the device side is checked. |
| 8 | X-DISC-2 and X-BLE-2 fix the product name; development images must use another | Names apply to the release image; the clients take the name as input. A different name alone may not keep Ideas away, since it also searches by service: see R-DEV-3. |
| 9 | Checkpoints use the defaults, references the owner's setup | Two sets: 5.3 in setup D, 5.2 in setup O |
| 10 | "No growing memory" has no number, and sleep restarts the program | 0 bytes between equal checkpoints, plus a run without sleep (S5-09, S5-10) |
| 11 | Spec writes labels in mixed case, captures show capitals | The capture wins, as 3.5 says |
| 12 | G3 asks for a memory curve from the release image; 6.6 does not list free memory as allowed | Allowed: it contains nothing of the forbidden column |
| 13 | REL-2 allows no personal name in the history, but Git records the owner's configured author name | Listed as an owner decision before publication, S1-04; every other finding is a FAIL |
| 14 | REQ-MIG-1 needs an old card to be recognized, but the spec gives no layout and the fact finder may not pass on names or structure | Recognize by the absence of this firmware's own mark on a card that holds recorder-like data; no fact about the old layout is needed or requested. Proof on a real old card is NEEDS PERSON. |

### 14.2 Changes after freezing

| Date | Item | Old text | New text | Reason |
|---|---|---|---|---|
| 2026-12-25 | R-LOC-3 | - | New item | The owner wants pairing without buttons on the USB cable |
