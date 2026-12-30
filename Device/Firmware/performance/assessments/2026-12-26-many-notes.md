# With thousands of notes the Recorder's buttons stay quick; syncing with Ideas and Delete all get slow

Simulated on 2026-12-26 with `build-host/many` (tests/budget/many.cpp), firmware c77288c. Every note is finished: 2 s of sound,
transcript, insights and formatted text. The card is assumed to read 1 MB/s with 0.5 ms for each access. A real card may
be faster. Time for computing is not counted.

| | 10 notes | 1000 | 3000 | 10,000 |
|---|---|---|---|---|
| Next row, also far down | 0.65 s | 0.65 s | 0.65 s | 0.65 s |
| Open the newest note | 1.03 s | 1.03 s | 1.03 s | 1.05 s |
| Stop a recording | 0.66 s | 0.67 s | 0.67 s | 0.67 s |
| Start to Home | 3.6 s | 3.6 s | 3.6 s | 3.6 s |
| Start after the card was in a computer | 3.7 s | 4.0 s | 4.6 s | 7.0 s |
| Start to the question about OpenAI | 3.2 s | 4.1 s | 6.3 s | 14.0 s |
| Delete one note | 0.08 s | 0.09 s | 0.10 s | 0.16 s |
| **Whole list for Ideas** | 0.2 s | **55 s** | **172 s** | **640 s** |
| **Delete all** | 0.5 s | **183 s** | **573 s** | **2133 s** |

While Ideas reads the list, the next row takes 0.68 s and opening the newest note 1.05 s (1000 and 3000 notes).

**Why the list is slow.** Likely: finding the files, not reading them. For each note the Recorder opens the insights and the
formatted text, and each time the card's folder is searched from its beginning. Ten notes cost 10 KB each, a full folder
of 100 costs 27 KB each, although the texts are the same size. Delete all has the same pattern. Ideas asks for the whole list in
every sync, also when nothing has changed; only the first 50 notes can come from memory.

**What it means.** The Recorder is awake and its radio on for that time in every sync, which costs battery. From roughly 1000 finished
notes on, one sync lasts about a minute.

**Suggested, in this order (not done):**
1. The Recorder names the state of its list, and Ideas asks for the notes only when that has changed.
2. The Recorder remembers where a note's files lie, so that folders are not searched. This helps the first sync and Delete all.

**Not known:** the speed on the real card, and the current drawn during a sync.
