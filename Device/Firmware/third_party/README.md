# Third-party code

| Folder | What | Version | Source | License |
|---|---|---|---|---|
| `fatfs/` | FatFs, generic FAT file system by ChaN | R0.16 with the security fixes of ESP-IDF v6.1.1 | `components/fatfs/src` of ESP-IDF v6.1.1 (`ff.c`, `ff.h`, `ffunicode.c`, `diskio.h`, unchanged) | FatFs license, a one-clause BSD-style license; text at the top of `ff.c` |
| `minimp3/` | MP3 decoder for the radio | commit a86cb039 | github.com/lieff/minimp3 (`minimp3.h`, unchanged) | CC0 1.0, text in the folder |

`fatfs/ffconf.h` is ours. The ESP-IDF component of the same name is not linked: host and device compile this
one copy, so the power-cut tests run the shipped code. Warnings are relaxed for this folder only.
