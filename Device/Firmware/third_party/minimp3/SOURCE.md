# minimp3

- Source: https://github.com/lieff/minimp3, file `minimp3.h`, unchanged
- Commit: `a86cb039a949337a271c7a342a73b3392628a882` (2026-12-13)
- License: CC0-1.0, see `LICENSE`
- SHA-256 of `minimp3.h`: `4cad6217a2aacbe0a0b3daef92832dc8b3c9157fead653b22d8e725708fb49a1`
- Fetch again: `gh api -H 'Accept: application/vnd.github.raw' 'repos/lieff/minimp3/contents/minimp3.h?ref=a86cb039a949337a271c7a342a73b3392628a882'`

`minimp3.c` is ours. It leaves out layers 1 and 2 and keeps the 16-bit output. Inside, the decoder calculates in
single precision, which the ESP32-S3 has in hardware; there is no double precision in the decoding path, and a
fixed-point decoder (Helix) would bring a license that is not MIT-like. One frame needs about 16 KB of stack.
