# Memory plan and stored secrets

Limits (rubric P-21): at least 38,960 bytes of internal memory free and 22,028 at the lowest point; aims 60,000 and
40,000. The tables below were made before a board was available; "estimate" marks what they assume.

**Measured on the owner's board** (2026-12-25, development image, Wi-Fi and Bluetooth sync not in use): 184,311 bytes of internal
memory free, 151,300 at the lowest point. **Not measured yet:** the same with Wi-Fi, Bluetooth and a transfer running, which
is the case the table estimates.

## Internal memory, release image

| Part | Bytes | Basis |
|---|---:|---|
| Free for use after the start, about: 0x3FCAA630 to 0x3FCE9710, 26,864 given back by the ROM, 32,768 beside the 32 KB data cache | 317,900 | link map, `heap/port/esp32s3/memory_layout.c` |
| Stacks of our tasks (table below) | -47,104 | source |
| Stacks of ESP-IDF: idle 2 x 1,536, calls between cores 2 x 1,280, timers 3,584, events 2,304, network 3,072, Wi-Fi 6,656, Bonjour 4,096, Bluetooth 5,120 + 4,096 | -34,560 | `sdkconfig`; Wi-Fi and the Bluetooth controller are estimates |
| Task records, about 26 x 400 | -10,400 | estimate |
| Sound DMA: 4 x 240 and 8 x 512 samples | -10,112 | `idf/audio.cpp` |
| Wi-Fi: 6 fixed receive buffers of 1,600 | -9,600 | `sdkconfig.defaults` |
| Wi-Fi driver | -35,000 | estimate |
| Bluetooth controller | -30,000 | estimate |
| Sockets and connections | -8,000 | estimate |
| Drivers: screen, card, clock chip, codec, USB | -5,000 | estimate |
| Small allocations below 1 KB, which always stay internal | -25,000 | estimate |
| **Free with everything on** | **about 102,900** | sum |
| Bursts: encrypted handshake, transfers, two apps at once | -25,000 | estimate |
| **Lowest** | **about 77,900** | sum |

The estimates may be wrong by 35 KB together before the lower aim is missed. 32 KB stay reserved for DMA
(`SPIRAM_MALLOC_RESERVE_INTERNAL`), so ordinary allocations cannot use up what Wi-Fi and the card need. Fixed memory
(`.dram0.data` + `.dram0.bss`) is measured by `tools/size_gate.py` at each build. The development image adds a console
task of 6,144 bytes and 2,048 bytes of buffers.

## Our tasks

Low priority runs on core 0, beside Wi-Fi and Bluetooth; the others on core 1. Low tasks with 6 KB or more, and every
task with 16 KB or more, have their stack in external memory (`idf/tasks.cpp`).

| Task | Priority | Stack | Where |
|---|---|---:|---|
| app | Normal | 12,288 | internal |
| screen | Normal | 4,096 | internal |
| sound (output) | Audio | 4,096 | internal |
| feed (reads notes for playback) | Normal | 6,144 | internal |
| capture | High | 4,096 | internal |
| store (writes recordings) | Normal | 6,144 | internal |
| wifi (connection) | Low | 4,096 | internal |
| flash (settings for tasks with an external stack) | Normal | 4,096 | internal |
| buttons | Audio | 2,048 | internal |
| ble (sync over Bluetooth) | Low | 6,144 | external |
| web servers | Low | 6,144 each | external |
| work (jobs of the application) | Low | 8,192 | external |
| cable (requests of Ideas over USB, release image) | Low | 6,144 | external |
| online | Low | 16,384 | external |
| radio | Normal | 28,672 | external |

While flash is written, both cores stop for tasks and data in external memory. Settings are therefore not written during
a recording, and the interrupts of sound and buttons run from internal memory.

Big local values do not belong on these stacks. On the real board, creating test notes overflowed the stack of `app`
(2026-12-24). The two largest values now live on the heap, the build rejects functions that need more than 2,000 bytes of stack,
and `verify` checks what each task has left.

## Buffers in external memory

Recording ring 327,680; radio 65,536; sound ahead of playback 64,000 to 96,000; card transactions 25,088;
card writes 16,384; online 16,384; encryption 16 KB in and 4 KB out per connection. Together below 0.7 MB of 8 MB.

## Stored secrets (spec W-4, Q14)

**Decision: Wi-Fi passwords, the API key and Bluetooth pairings are stored without encryption.** Someone who holds the
board can read them over USB. The guide must say so, and advise a limited key that can be withdrawn.

- *Removed means gone.* Settings are opened with `NVS_READWRITE_PURGE`: ESP-IDF 6.1.1 then overwrites an entry with zeros
  when it is erased or replaced, and reports a failure to do so. A purge at each start finishes one that a power cut
  interrupted. A full reset erases the whole partition. Pairings are purged in the same way.
- *Nothing leaks by the way.* There is no partition for crash dumps, Wi-Fi keeps no copy of its own, and a release image
  logs categories only.
- *What encryption would need.* ESP-IDF can encrypt NVS with a key derived by the chip's HMAC unit (`NVS_SEC_KEY_PROTECT_USING_HMAC`)
  or with flash encryption. Both write an eFuse key block, once and for ever. The first keeps the board open for other
  firmware, but for the same reason protects only against reading the flash: a changed program on the same chip can ask
  the HMAC unit for the same key. Real protection needs Secure Boot and flash encryption, which can lock owners out of
  their own board. So nothing here writes an eFuse. If this changes, the HMAC scheme is the one to offer, as a step the
  owner chooses.
